#!/usr/bin/env python3
"""Stage 78, Step 51: take the picture Altirra shows (the client area of its main window) as pixels.

Altirra is run through `altirra_run.run(..., keep_open=True)` with a last breakpoint that stops the machine (the screen stays as
it was at that frame); `grab()` then copies the window with PrintWindow. The display is set to point sampling and an integer
scale in the portable settings (`ensure_display`), so that one colour clock and one scan line are whole blocks of pixels.
All pictures are derived material: local only (ADR-0001).
"""
import ctypes
import ctypes.wintypes as wt
import os
import struct
import subprocess
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_keys as K  # noqa: E402
import altirra_run as A  # noqa: E402

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32


class BIH(ctypes.Structure):
    _fields_ = [("biSize", wt.DWORD), ("biWidth", wt.LONG), ("biHeight", wt.LONG), ("biPlanes", wt.WORD),
                ("biBitCount", wt.WORD), ("biCompression", wt.DWORD), ("biSizeImage", wt.DWORD), ("x", wt.LONG),
                ("y", wt.LONG), ("c", wt.DWORD), ("i", wt.DWORD)]


def ensure_display():
    """Point sampling, no scan-line effect, integer-fit stretch: the settings the picture comparisons need."""
    ini = os.path.join(os.path.dirname(A.ALTIRRA), "Altirra.ini")
    text = open(ini, newline="", errors="replace").read()
    q = chr(34)
    for key, value in (("Display: Filter mode", 0), ("Display: Stretch mode", 3)):
        import re
        text = re.sub(q + re.escape(key) + q + r" = \d+", q + key + q + " = %d" % value, text)
    open(ini, "w", newline="").write(text)


def altirra_pid():
    out = subprocess.run(["tasklist", "/FI", "IMAGENAME eq Altirra64.exe", "/FO", "CSV", "/NH"], capture_output=True, text=True).stdout
    return int(out.split(",")[1].strip(chr(34))) if "Altirra64" in out else None


def grab():
    """(width, height, bytes of BGRA) of Altirra's window client area."""
    hwnd = K.find_window(altirra_pid())
    rc = wt.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(rc))
    w, h = rc.right, rc.bottom
    hdc = user32.GetDC(hwnd)
    mdc = gdi32.CreateCompatibleDC(hdc)
    bmp = gdi32.CreateCompatibleBitmap(hdc, w, h)
    gdi32.SelectObject(mdc, bmp)
    user32.PrintWindow(hwnd, mdc, 3)
    bi = BIH(40, w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mdc, bmp, 0, h, buf, ctypes.byref(bi), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mdc)
    user32.ReleaseDC(hwnd, hdc)
    return w, h, buf.raw


def write_png(path, w, h, bgra):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        row = bgra[y * w * 4:(y + 1) * w * 4]
        raw += bytes(b for x in range(w) for b in (row[x * 4 + 2], row[x * 4 + 1], row[x * 4]))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                           chunk(b"IDAT", zlib.compress(bytes(raw))) + chunk(b"IEND", b""))


def pixel(data, w, x, y):
    i = (y * w + x) * 4
    return data[i + 2], data[i + 1], data[i]  # R, G, B


def shot_of_run(commands, last_frame, cart=None, timeout=300):
    """Runs Altirra with `commands` (they must stop the machine with the sentinel after frame `last_frame`), takes the picture
    while the machine stands, and ends Altirra. Returns (w, h, bgra)."""
    ensure_display()
    ok = A.run(commands, A.WORK, timeout=timeout, keep_open=True, cart=cart)
    try:
        if not ok:
            raise RuntimeError("Altirra did not reach the breakpoint")
        return grab()
    finally:
        A.kill_altirra()
