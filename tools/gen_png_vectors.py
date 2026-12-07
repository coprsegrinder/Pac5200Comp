#!/usr/bin/env python3
"""Make tests/png_vectors.hpp, the PNG reader's test data (Step 73): small made-up PNG files of every kind the reader
takes (colour types, row filters, stored / fixed / dynamic deflate, split IDAT) with the pixels Pillow reads from them,
and the SHA-256 of the pixels Pillow reads from the CRT shaders' lookup textures. Needs Pillow.

Usage: python -I tools/gen_png_vectors.py [--check]
"""
import hashlib
import io
import os
import struct
import sys
import zlib

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "tests", "png_vectors.hpp")
LUTS = ["trinitron-lut.png", "inv-trinitron-lut.png", "nec-lut.png", "ntsc-lut.png"]
CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}


def chunk(name, body):
    return struct.pack(">I", len(body)) + name + body + struct.pack(">I", zlib.crc32(name + body))


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if pa <= pb and pa <= pc else b if pb <= pc else c


def make(ctype, width, height, level, strategy, filters, pieces=1):
    bpp = CHANNELS[ctype]
    n = width * bpp
    state = ctype * 977 + width
    rows = []
    for y in range(height):
        row = []
        for x in range(n):
            state = (state * 1103515245 + 12345) & 0x7FFFFFFF
            value = ((x // bpp) * 7 + y * 13) & 0xFF if (y // 3) % 2 else (state >> 16) & 0xFF
            row.append(value % 5 if ctype == 3 else value)
        rows.append(row)
    raw = bytearray()
    for y, row in enumerate(rows):
        f = filters[y % len(filters)]
        raw.append(f)
        for x in range(n):
            a = row[x - bpp] if x >= bpp else 0
            b = rows[y - 1][x] if y else 0
            c = rows[y - 1][x - bpp] if y and x >= bpp else 0
            raw.append((row[x] - (0, a, b, (a + b) // 2, paeth(a, b, c))[f]) & 0xFF)
    z = zlib.compressobj(level, zlib.DEFLATED, 15, 8, strategy)
    data = z.compress(bytes(raw)) + z.flush()
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, ctype, 0, 0, 0))
    if ctype == 3:
        out += chunk(b"PLTE", bytes([255, 0, 0, 0, 255, 0, 0, 0, 255, 9, 8, 7, 250, 240, 230]))
    size = (len(data) + pieces - 1) // pieces
    for i in range(pieces):
        out += chunk(b"IDAT", data[i * size:(i + 1) * size])
    return out + chunk(b"IEND", b"")


def wrap(ctype, width, height, data, palette=b""):
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, ctype, 0, 0, 0))
    if palette:
        out += chunk(b"PLTE", palette)
    return out + chunk(b"IDAT", data) + chunk(b"IEND", b"")


def refused_files():
    stored = bytearray(zlib.compress(bytes([0, 1, 2, 3]), 0))
    stored[5] ^= 1  # the stored block's complement of its length no longer fits it
    return [
        ("bad_filter", wrap(0, 3, 1, zlib.compress(bytes([5, 1, 2, 3])))),
        ("bad_palette_index", wrap(3, 2, 1, zlib.compress(bytes([0, 0, 1])), bytes([1, 2, 3]))),
        ("bad_stored_length", wrap(0, 3, 1, bytes(stored))),
        ("too_much_data", wrap(0, 3, 1, zlib.compress(bytes([0, 1, 2, 3, 4])))),
        ("too_little_data", wrap(0, 3, 1, zlib.compress(bytes([0, 1, 2])))),
    ]


def array(data):
    lines = []
    for i in range(0, len(data), 20):
        lines.append("    " + " ".join("%d," % b for b in data[i:i + 20]))
    return "\n".join(lines)


def build():
    cases = []
    every = [0, 1, 2, 3, 4]
    for ctype, kind in ((0, "grey"), (2, "rgb"), (3, "palette"), (4, "grey_alpha"), (6, "rgba")):
        cases.append((kind + "_dynamic", make(ctype, 19, 15, 9, zlib.Z_DEFAULT_STRATEGY, every)))
    cases.append(("stored", make(2, 17, 11, 0, zlib.Z_DEFAULT_STRATEGY, every)))
    cases.append(("fixed", make(6, 21, 12, 9, zlib.Z_FIXED, every)))
    cases.append(("split", make(2, 23, 13, 6, zlib.Z_DEFAULT_STRATEGY, [4, 3, 2, 1], pieces=5)))
    cases.append(("long_matches", make(0, 600, 6, 9, zlib.Z_RLE, [2])))
    cases.append(("one_pixel", make(6, 1, 1, 9, zlib.Z_DEFAULT_STRATEGY, [0])))
    cases.append(("one_wide", make(2, 1, 9, 9, zlib.Z_DEFAULT_STRATEGY, every)))
    cases.append(("one_high", make(0, 9, 1, 9, zlib.Z_DEFAULT_STRATEGY, every)))
    out = ["#pragma once", "// Made by tools/gen_png_vectors.py: do not edit.", "#include <cstddef>", "#include <cstdint>", "",
           "namespace png_vectors {", ""]
    for name, png in cases:
        image = Image.open(io.BytesIO(png))
        image.load()
        pixels = image.convert("RGBA").tobytes()
        out += ["inline const std::uint8_t %s_png[] = {" % name, array(png), "};",
                "inline const std::uint8_t %s_rgba[] = {" % name, array(pixels), "};", ""]
    for name, png in refused_files():
        out += ["inline const std::uint8_t %s_png[] = {" % name, array(png), "};", ""]
    out += ["struct Refused {", "    const char *name;", "    const std::uint8_t *png;", "    std::size_t png_size;",
            "};", "inline const Refused refused[] = {"]
    out += ['    {"%s", %s_png, sizeof %s_png},' % (name, name, name) for name, _ in refused_files()]
    out += ["};", ""]
    out += ["struct Case {", "    const char *name;", "    const std::uint8_t *png;", "    std::size_t png_size;",
            "    const std::uint8_t *rgba;", "    std::size_t rgba_size;", "};", "inline const Case cases[] = {"]
    for name, _ in cases:
        out.append('    {"%s", %s_png, sizeof %s_png, %s_rgba, sizeof %s_rgba},' % (name, name, name, name, name))
    out += ["};", "", "struct Lut {", "    const char *name;", "    const char *sha256_of_rgba;", "};", "inline const Lut luts[] = {"]
    folder = os.path.join(ROOT, "third-party", "crt-shaders", "crt", "shaders", "guest", "advanced", "lut")
    for name in LUTS:
        pixels = Image.open(os.path.join(folder, name)).convert("RGBA").tobytes()
        out.append('    {"%s", "%s"},' % (name, hashlib.sha256(pixels).hexdigest()))
    out += ["};", "", "} // namespace png_vectors", ""]
    return "\n".join(out)


def main():
    text = build()
    if "--check" in sys.argv:
        same = open(OUT, encoding="utf-8").read().split() == text.split()
        print("PASS" if same else "FAIL: tests/png_vectors.hpp differs")
        return 0 if same else 1
    open(OUT, "w", encoding="utf-8", newline="\n").write(text)
    print("wrote %s (%d bytes)" % (OUT, len(text)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
