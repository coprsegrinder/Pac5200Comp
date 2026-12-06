#!/usr/bin/env python3
"""The CRT shaders against an independent calculation (Step 74).

`tests/crt_shot.cpp` draws a picture through a preset on the machine's OpenGL driver. This script does what the two
shaders say, line by line, in numpy (float32), for the same picture at the same size, and compares the two pictures:
the sizes the shaders are given, the placing of the picture, the passes' filtering and the final colours are right
only if they agree.

  python -I tools/check_crt.py <crt_shot.exe> [--keep DIR]

The pictures are made-up (every kind of edge and colour) at several output sizes, among them whole multiples of the
picture and others, and a picture that is not the machine's own size (as the unlocked frame rate gives, 4 times as fine).
Ends with 77 where the machine has no OpenGL 4.5.
"""
import os
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CRT = os.path.join(ROOT, "third-party", "crt-shaders", "crt")
W, H = 336, 240
TOLERANCE = 8  # of 255, where a colour is made by the graphics card's own interpolation (see `compare`)
FEW = 3e-4  # the share of pixels that may differ more (an edge that the card and numpy round differently)


def fit(out_w, out_h):
    """The picture's rectangle, as `picture_fit.hpp` gives it: x, y, w, h."""
    f = min(out_w / W, out_h / H)
    w, h = max(1, int(W * f)), max(1, int(H * f))
    return (out_w - w) // 2, (out_h - h) // 2, w, h


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def nearest(tex, u, v):
    """texture() of a nearest-filtered sampler with a black border: tex is (h, w, 3), u and v in 0..1."""
    h, w, _ = tex.shape
    x = np.floor(u * w).astype(np.int64)
    y = np.floor(v * h).astype(np.int64)
    inside = (x >= 0) & (x < w) & (y >= 0) & (y < h)
    out = tex[np.clip(y, 0, h - 1), np.clip(x, 0, w - 1)]
    return np.where(inside[..., None], out, 0).astype(np.float32)


def linear(tex, u, v):
    """texture() of a linear sampler with a black border."""
    h, w, _ = tex.shape
    x = u * w - 0.5
    y = v * h - 0.5
    x0, y0 = np.floor(x), np.floor(y)
    fx, fy = (x - x0)[..., None], (y - y0)[..., None]
    x0, y0 = x0.astype(np.int64), y0.astype(np.int64)

    def at(xx, yy):
        inside = (xx >= 0) & (xx < w) & (yy >= 0) & (yy < h)
        return np.where(inside[..., None], tex[np.clip(yy, 0, h - 1), np.clip(xx, 0, w - 1)], 0)

    return ((at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy)
            + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy).astype(np.float32)


def coordinates(rect):
    """vTexCoord of every pixel of the picture's rectangle (the first row the picture's top)."""
    _, _, w, h = rect
    u = (np.arange(w, dtype=np.float32) + 0.5) / w
    v = (np.arange(h, dtype=np.float32) + 0.5) / h
    return np.meshgrid(u, v)


def zfast(tex, rect, overrides):
    p = dict(WARP=0.03, BLURSCALEX=0.5, sharp=5.0, chroma_gain=1.0, LOWLUMSCAN=6.0, HILUMSCAN=8.0, BRIGHTBOOST=1.25,
             MASK_DARK=0.25, MASK_FADE=0.8, FINEMASK=0.0)
    p.update(overrides)
    _, _, ow, oh = rect
    u, v = coordinates(rect)
    sw, sh = np.float32(tex.shape[1]), np.float32(tex.shape[0])
    mask_fade = np.float32(0.3333 * p["MASK_FADE"])
    maskx = u * ow
    pos = np.stack([u, v], -1) * 2 - 1
    pos = pos * np.stack([1 + pos[..., 1] ** 2 * p["WARP"], 1 + pos[..., 0] ** 2 * p["WARP"] * 1.5], -1)
    pos = pos * 0.5 + 0.5
    corn = np.minimum(pos, 1 - pos)
    corn_x = np.float32(0.00001) / corn[..., 0]
    px, py = pos[..., 0] * sw, pos[..., 1] * sh
    ix, iy = np.floor(px) + 0.5, np.floor(py) + 0.5
    fx, fy = px - ix, py - iy
    qx, qy = (ix + 4 * fx ** 3) / sw, (iy + 4 * fy ** 3) / sh
    qx = qx + (pos[..., 0] - qx) * p["BLURSCALEX"]
    Y = fy * fy
    YY = Y * Y
    whichmask = np.mod(np.floor(maskx) * -0.4999, 1.0)
    mask = 1.0 + (whichmask < 0.5) * -p["MASK_DARK"] if p["FINEMASK"] == 0 else None
    if mask is None:
        whichmask = np.mod(np.floor(maskx) * -0.3333, 1.0)
        mask = 1.0 + (whichmask <= 0.33333) * -p["MASK_DARK"]

    def yiq(rgb):
        r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
        return np.stack([0.299 * r + 0.587 * g + 0.114 * b, 0.596 * r - 0.274 * g - 0.322 * b,
                         0.211 * r - 0.523 * g + 0.312 * b], -1)

    dx = np.float32(1.0) / sw
    res = [yiq(linear(tex, qx + k * dx, qy)) for k in (0, -1, -2, 1, 2)]
    y_final = (p["sharp"] * res[0][..., 0] + res[1][..., 0] + res[3][..., 0]) * (1.0 / (p["sharp"] + 2.0))
    i_ = (res[0][..., 1] + res[1][..., 1] + res[3][..., 1]) * 0.3333 * 1.2
    q_ = (res[0][..., 2] + res[1][..., 2] + res[2][..., 2] + res[3][..., 2] + res[4][..., 2]) * 0.2 * 0.8
    i_, q_ = i_ * p["chroma_gain"], q_ * p["chroma_gain"]
    colour = np.stack([y_final + 0.956 * i_ + 0.621 * q_, y_final - 0.272 * i_ - 0.647 * q_,
                       y_final - 1.106 * i_ + 1.703 * q_], -1)
    weight = p["BRIGHTBOOST"] - p["LOWLUMSCAN"] * (Y - 2.05 * YY)
    weight_b = 1.0 - p["HILUMSCAN"] * (YY - 2.8 * YY * Y)
    fade = np.sum(colour * mask_fade, -1)
    colour = colour * (weight * mask + (weight_b - weight * mask) * fade)[..., None]
    if p["WARP"] != 0:
        cut = (corn[..., 1] < corn_x) | (corn_x < 0.00001)
        colour = np.where(cut[..., None], 0, colour)
    return colour


def aperture(tex, rect, overrides):
    p = dict(SHARPNESS_IMAGE=1.0, SHARPNESS_EDGES=3.0, GLOW_WIDTH=0.5, GLOW_HEIGHT=0.5, GLOW_HALATION=0.1,
             GLOW_DIFFUSION=0.05, MASK_COLORS=2.0, MASK_STRENGTH=0.3, MASK_SIZE=1.0, SCANLINE_SIZE_MIN=0.5,
             SCANLINE_SIZE_MAX=1.5, SCANLINE_SHAPE=2.5, SCANLINE_OFFSET=1.0, GAMMA_INPUT=2.4, GAMMA_OUTPUT=2.4,
             BRIGHTNESS=1.5)
    p.update(overrides)
    _, _, ow, oh = rect
    u, v = coordinates(rect)
    sw, sh = tex.shape[1], tex.shape[0]
    gamma = lambda c: np.power(c, np.float32(p["GAMMA_INPUT"]))
    scale = np.floor(np.float32(oh) * (1.0 / sh))
    offset = 1.0 / scale * 0.5
    if scale % 2:
        offset = 0.0
    cu = (u * sw) / sw
    cv = (v * sh - offset * p["SCANLINE_OFFSET"]) / sh

    def tex2d(a, b):
        return gamma(nearest(tex, a, b))

    def blur(m, dist, rad):
        x = np.stack([dist - 1, dist, dist + 1], -1) / rad
        w = np.exp2(-x * x)
        return (m[0] * w[..., 0:1] + m[1] * w[..., 1:2] + m[2] * w[..., 2:3]) / np.sum(w, -1, keepdims=True)

    # the Gaussian glow
    pix_x, pix_y = cu * sw, cv * sh
    tc_x, tc_y = (np.floor(pix_x) + 0.5) / sw, (np.floor(pix_y) + 0.5) / sh
    dist_x, dist_y = -(pix_x - np.floor(pix_x) - 0.5), -(pix_y - np.floor(pix_y) - 0.5)
    lines = []
    for row in (-1, 0, 1):
        cols = [tex2d(tc_x + k / sw, tc_y + row / sh) for k in (-1, 0, 1)]
        lines.append(blur(cols, dist_x[..., None][..., 0], p["GLOW_WIDTH"]))
    glow = blur(lines, dist_y, p["GLOW_HEIGHT"])

    def lanczos(sharp):
        tsx = sw * sharp
        pxx = cu * tsx - 0.5
        pyy = cv * sh
        tcx = (np.floor(pxx) + 0.5) / tsx
        tcy = (np.floor(pyy) + 0.001) / sh if False else (np.floor(pyy) + 0.001) / sh
        d = pxx - np.floor(pxx)
        coef = np.pi * np.stack([d + 1, d, d - 1, d - 2], -1)
        coef = np.maximum(np.abs(coef), 1e-5)
        coef = 2.0 * np.sin(coef) * np.sin(coef / 2.0) / (coef * coef)
        coef = coef / np.sum(coef, -1, keepdims=True)
        c1 = tex2d(tcx, tcy)
        c2 = tex2d(tcx + 1.0 / tsx, tcy)
        return c1 * (coef[..., 0:1] + coef[..., 1:2]) + c2 * (coef[..., 2:3] + coef[..., 3:4])

    soft, sharp = lanczos(p["SHARPNESS_IMAGE"]), lanczos(p["SHARPNESS_EDGES"])
    # a product of two filter results that the rounding left a hair below 0 is 0 (the card's sqrt and pow give 0)
    sharp, soft = np.maximum(sharp, 0), np.maximum(soft, 0)
    col = np.sqrt(sharp * soft)
    beam = p["SCANLINE_SIZE_MIN"] + (p["SCANLINE_SIZE_MAX"] - p["SCANLINE_SIZE_MIN"]) * np.power(
        soft, 1.0 / p["SCANLINE_SHAPE"])
    x_mul = 2.0 / beam
    x_off = x_mul * 0.5
    frac_y = (cv * sh) - np.floor(cv * sh)
    col = col * (smoothstep(0, 1, 1.0 - np.abs(frac_y[..., None] * x_mul - x_off)) * x_off)
    glow = np.clip(glow - col, 0, 1)
    col = col + glow * glow * p["GLOW_HALATION"]
    i = np.mod(np.floor(u * ow / p["MASK_SIZE"]), p["MASK_COLORS"])
    maskw = np.where((i == 0)[..., None], np.array([1.0, 0.0, 1.0 - (p["MASK_COLORS"] - 2.0)]),
                     np.where((i == 1)[..., None], np.array([0.0, 1.0, 0.0]), np.array([0.0, 0.0, 1.0])))
    col = col + (col * maskw * p["MASK_COLORS"] - col) * p["MASK_STRENGTH"]
    col = col + glow * p["GLOW_DIFFUSION"]
    return np.power(np.maximum(col * p["BRIGHTNESS"], 0), 1.0 / p["GAMMA_OUTPUT"])


SHADERS = {"zfast-crt-composite.slangp": zfast, "crt-aperture.slangp": aperture}


def pictures():
    """Made-up pictures: every colour, hard edges, lines one pixel wide, a gradient, noise."""
    rng = np.random.default_rng(7)
    out = {}
    noise = rng.integers(0, 256, (H, W, 3), dtype=np.uint8)
    out["noise"] = noise
    bars = np.zeros((H, W, 3), np.uint8)
    for x in range(W):
        bars[:, x] = [(x * 5) % 256, (x * 3) % 256, (x * 11) % 256]
    bars[::7, :] = 255
    bars[:, ::13] = 0
    bars[100:140, 100:200] = [255, 128, 0]
    out["bars"] = bars
    ramp = np.zeros((H, W, 3), np.uint8)
    ramp[..., 0] = np.linspace(0, 255, W)[None, :]
    ramp[..., 1] = np.linspace(255, 0, H)[:, None]
    ramp[..., 2] = 40
    ramp[0] = [255, 255, 255]
    ramp[-1] = [255, 0, 0]
    ramp[:, 0] = [0, 255, 0]
    ramp[:, -1] = [0, 0, 255]
    out["ramp"] = ramp
    return out


def compare(name, got, want, rect, tolerance, few):
    x, y, w, h = rect
    outside = np.ones(got.shape[:2], bool)
    outside[y:y + h, x:x + w] = False
    if got[outside].max(initial=0) != 0:
        return "%s: not black outside the picture's rectangle" % name
    diff = np.abs(got[y:y + h, x:x + w].astype(np.int32) - want.astype(np.int32))
    bad = np.mean(np.max(diff, -1) > tolerance)
    worst = diff.max()
    print("  %-48s mean difference %.3f, worst %3d, %.4f%% beyond %d" % (name, diff.mean(), worst, bad * 100, tolerance))
    if bad > few:
        return "%s: %.3f%% of the pixels differ by more than %d" % (name, bad * 100, tolerance)
    return None


def main():
    exe = os.path.abspath(sys.argv[1])
    keep = sys.argv[sys.argv.index("--keep") + 1] if "--keep" in sys.argv else None
    failures = []
    sizes = [(1008, 720), (672, 480), (1920, 1080), (2560, 1440), (1000, 700), (800, 900), (1344, 960)]
    with tempfile.TemporaryDirectory() as tmp:
        for kind, picture in pictures().items():
            source = os.path.join(tmp, kind + ".bmp")
            Image.fromarray(picture).save(source)
            tex = picture.astype(np.float32) / 255.0
            for preset, function in SHADERS.items():
                for out_w, out_h in sizes:
                    if kind != "noise" and (out_w, out_h) not in ((1008, 720), (1920, 1080)):
                        continue
                    result = os.path.join(tmp, "result.bmp")
                    # crt-aperture at a whole even scale puts its scanline on an exact tie of two rows, which the
                    # card and numpy break differently: a scanline offset a little off the tie is the same picture
                    extra = {}
                    if preset.startswith("crt-aperture") and (out_h // H) % 2 == 0 and out_h % H == 0:
                        extra = {"SCANLINE_OFFSET": 0.97}
                    r = subprocess.run([exe, os.path.join(CRT, preset), source, str(out_w), str(out_h), result]
                                       + ["%s=%g" % kv for kv in extra.items()], capture_output=True, text=True)
                    if r.returncode == 77:
                        print(r.stdout.strip())
                        return 77
                    if r.returncode != 0:
                        failures.append("%s %s: %s" % (preset, kind, r.stderr.strip()))
                        continue
                    got = np.array(Image.open(result).convert("RGB"))
                    rect = fit(out_w, out_h)
                    want = np.clip(np.rint(function(tex, rect, extra) * 255.0), 0, 255)
                    if keep:
                        Image.fromarray(got).save(os.path.join(keep, "%s-%s-%dx%d.png" % (preset[:5], kind, out_w, out_h)))
                    message = compare("%s %s %dx%d" % (preset[:-6], kind, out_w, out_h), got, want, rect, TOLERANCE, FEW)
                    if message:
                        failures.append(message)
        # a picture 4 times as fine in each direction, as the unlocked frame rate gives it: brought back to 336 x 240
        fine = np.repeat(np.repeat(pictures()["bars"], 4, 0), 4, 1)
        source = os.path.join(tmp, "fine.bmp")
        Image.fromarray(fine).save(source)
        for preset, function in SHADERS.items():
            result = os.path.join(tmp, "result.bmp")
            subprocess.run([exe, os.path.join(CRT, preset), source, "1008", "720", result], check=True)
            got = np.array(Image.open(result).convert("RGB"))
            want = np.clip(np.rint(function(pictures()["bars"].astype(np.float32) / 255.0, fit(1008, 720), {}) * 255.0), 0, 255)
            message = compare("%s the enlarged picture, 1008x720" % preset[:-6], got, want, fit(1008, 720), TOLERANCE, FEW)
            if message:
                failures.append(message)
    for f in failures:
        print("FAIL:", f)
    print("%d failures" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
