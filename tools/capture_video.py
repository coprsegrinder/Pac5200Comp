#!/usr/bin/env python3
"""Stage 78, Step 51: record what Altirra shows and what produced it, to check the port's video model.

For a scene (name, frame, whether START is pressed at frame 700): Altirra runs the original game muted and stops at the
vertical blank of `frame` (the display of that frame is complete); this tool takes
  - the picture (Altirra's window; `altirra_shot.py`), cut into cells of one half colour clock by one scan line (336 x 240);
  - the RAM (`$0000-$3FFF`) at that moment;
  - every write to the GTIA (`$C000-$C01F`) and ANTIC (`$D400-$D40F`) registers since power-on, with frame, scan line and
    cycle: replayed to the state at the start of the frame (`I` lines) and the writes of the frame itself (`E` lines).
Output `analysis/step51/scene_<name>.txt` (local, ADR-0001), read by `tests/test_video.cpp` and `tools/video_fit.py`.

Geometry of the picture (measured with `make_test_carts.py palette`): the picture is scaled by 3 (one half colour clock = 3 pixels,
one scan line = 3 pixels), scan line 8 at the top of the window, the left edge of the picture at x = 208.

Usage: python -I tools/capture_video.py <name> <frame> [start|clear2]   (clear2: START, then two scripted board clears: the intermission)
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_run as A  # noqa: E402
import altirra_shot as S  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "analysis", "step51")
X0, Y0 = 208, 0           # picture origin in the window (pixels); scan line 8 is at Y0
CELLS, LINES = 336, 240   # the picture: half colour clocks (168 colour clocks), scan lines 8-247


def commands(frame, start, clear=False):
    W = A.WORK
    c = [".logopen " + os.path.join(W, "log.txt"),
         'bta -q w C000 L20 "G %04X %02X f=%d v=%d h=%d" address value @frame @vpos @hpos',
         'bta -q w D400 L10 "A %04X %02X f=%d v=%d h=%d" address value @frame @vpos @hpos']
    if start:
        c.append('bx "pc=$85D1 and @frame>=700 and @t0=$00" "r @t0 $01; r a 0c; r pc 85e5; g"')
    if clear:  # two scripted board clears (the dot counter forced one short of the end, as in tools/dynamic.py): the intermission follows
        c.append('bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"')
        c.append('bx -n "pc=$85D1 and @frame>=1285 and @t1=$01" "r @t1 $02; e 3e 01; e 3c 03"')
    # CAPTURE_EXTRA=<file>: debugger command lines to add (a scripted stick: `bx -n` breakpoints that write the pots `$11`/`$12` at the deferred handler)
    extra = os.environ.get("CAPTURE_EXTRA", "")
    if extra:
        c += [line.strip() for line in open(extra, encoding="utf-8") if line.strip()]
    # CAPTURE_POKES="900:67=BE,63=BE": the debugger writes these bytes (hexadecimal address=value) at the first deferred handler from that frame
    pokes = os.environ.get("CAPTURE_POKES", "")
    if pokes:
        at, items = pokes.split(":")
        c.append('bx -n "pc=$85D1 and @frame>=%s and @t4=$00" "r @t4 $01; %s"' % (at, "; ".join("e " + i.replace("=", " ") for i in items.split(","))))
    c += ['bx "pc=$85D1 and @frame>=%d" ".writemem %s 0 L4000; .logclose; .writemem %s 0 L1"'
          % (frame, os.path.join(W, "ram.bin"), os.path.join(W, "done.flag")), "g"]
    return c


def quantize(data, w, palette):
    """The picture as colour values: for every half colour clock (336) and scan line (240) the value whose RGB the pixel has."""
    inverse = {}
    for value, rgb in palette.items():
        inverse.setdefault(rgb, value)
    rows = []
    for line in range(LINES):
        y = Y0 + 3 * line + 1
        if line < 1 or line >= 238:                  # under the window frame or below the pane: not on the picture
            rows.append(bytes([0xFF]) * CELLS)
            continue
        row = bytearray()
        for hx in range(CELLS):
            x = X0 + 3 * hx + 1
            rgb = S.pixel(data, w, x, y)
            row.append(inverse.get(rgb, 0xFF if rgb != (0, 0, 0) else 0))
        rows.append(bytes(row))
    return rows


def load_palette():
    path = os.path.join(OUT, "palette.txt")
    pal = {0: (0, 0, 0)}
    for ln in open(path):
        v, r, g, b = (int(t) for t in ln.split())
        pal[v] = (r, g, b)
    return pal


def parse_writes(text, frame):
    state, events = {}, []
    for m in re.finditer(r"^([GA]) ([0-9A-F]{4}) ([0-9A-F]{2}) f=(\d+) v=(\d+) h=(\d+)", text, re.M):
        addr, val, f, v, h = int(m.group(2), 16), int(m.group(3), 16), int(m.group(4)), int(m.group(5)), int(m.group(6))
        if f < frame:
            state[addr] = val
        elif f == frame:
            events.append((v, h, addr, val))
    return state, events


def run(name, frame, start, clear=False):
    ok = S.ensure_display() or True
    ok = A.run(commands(frame, start or clear, clear), A.WORK, timeout=900, keep_open=True)
    try:
        if not ok:
            raise RuntimeError("Altirra did not reach frame %d" % frame)
        w, h, data = S.grab()
    finally:
        A.kill_altirra()
    text = open(os.path.join(A.WORK, "log.txt"), errors="replace").read()
    ram = open(os.path.join(A.WORK, "ram.bin"), "rb").read()
    state, events = parse_writes(text, frame)
    os.makedirs(OUT, exist_ok=True)
    S.write_png(os.path.join(OUT, "scene_%s.png" % name), w, h, data)
    palette = load_palette()
    rows = quantize(data, w, palette)
    with open(os.path.join(OUT, "scene_%s.txt" % name), "w", newline="\n") as f:
        f.write("FRAME;%d\nRAM;%s\n" % (frame, ram.hex()))
        for addr in sorted(state):
            f.write("I;%04X;%02X\n" % (addr, state[addr]))
        for v, h, addr, val in events:
            f.write("E;%d;%d;%04X;%02X\n" % (v, h, addr, val))
        for r in rows:
            f.write("P;%s\n" % r.hex())
    with open(os.path.join(OUT, "scenes.txt"), "a", newline=chr(10)) as f:
        f.write(name + chr(10))
    print(name, "frame", frame, len(state), "registers,", len(events), "writes in the frame,", sum(1 for r in rows for b in r if b == 0xFF), "pixels unknown")


def calibrate_palette():
    """Runs the palette cartridge (`make_test_carts.py`): the 127 colour values 02-FE as bars of one scan line, read back as RGB."""
    cart = os.path.join(OUT, "palette.a52")
    cmds = ['bx "@frame>=900" ".writemem %s 0 L1"' % os.path.join(A.WORK, "done.flag"), "g"]
    w, h, data = S.shot_of_run(cmds, 900, cart=cart, timeout=300)
    bars, prev, count = [], None, 0
    for y in range(h):
        rgb = S.pixel(data, w, X0 + 500, y)
        if rgb == prev:
            count += 1
        else:
            if prev is not None and count == 3:
                bars.append(prev)
            prev, count = rgb, 1
    if len(bars) != 127:
        raise RuntimeError("expected 127 colour bars, found %d" % len(bars))
    with open(os.path.join(OUT, "palette.txt"), "w", newline=chr(10)) as f:
        for i, rgb in enumerate(bars):
            f.write("%d %d %d %d" % (2 + 2 * i, *rgb) + chr(10))
    print("palette: 127 colours")


def main(argv):
    if argv[1:] == ["palette"]:
        calibrate_palette()
        return 0
    if len(argv) < 3:
        print(__doc__)
        return 2
    run(argv[1], int(argv[2]), len(argv) > 3 and argv[3] == "start", len(argv) > 3 and argv[3] == "clear2")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
