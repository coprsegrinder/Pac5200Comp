#!/usr/bin/env python3
"""Stage 80, Step 52: the RAM of the original game at every vertical blank, as checksums, to check the frame driver.

Altirra runs the game muted (`altirra_run.py`); at every deferred vertical-blank handler (`$85D1`, frames 250 up to `last`) the
debugger prints the CRC-32 of six ranges of RAM that the frame driver must reproduce: the ranges leave out the bytes the console
firmware owns (RTCLOK `$01-$02`, ATRACT `$04`, PCOLR0 `$08`, the pots `$11-$18`), the variables the interrupt handlers
write (`$20` DliStep, `$4A` FrameWait, `$4B` VblCount: their value at a vertical blank depends on where in the frame the
snapshot is) and the stack page. START is pressed at frame
700 as in the earlier captures (the key handler is entered instead of the deferred handler, as `tools/system.py` does).
`clear2` adds the two scripted board clears of `tools/dynamic.py`, which lead to the intermission.

Output `analysis/step52/frames_<name>.txt` (local, ADR-0001): `F;frame;crc;crc;crc;crc;crc;crc` per frame.
Usage: python -I tools/capture_frames.py <name> <last frame> [clear2 [frames whose whole RAM is kept]]
       python -I tools/capture_frames.py events 0 script    the inputs of tests/script_events.txt (Step 78): moves of the
       stick (written into the pots' RAM at each deferred handler) and keys; the last frame is the script's.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_run as A  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "analysis", "step52")
# (first address, length) as the debugger takes them (hexadecimal): the RAM the frame driver reproduces
RANGES = ((0x00, 0x01), (0x03, 0x01), (0x05, 0x03), (0x09, 0x08), (0x19, 0x07), (0x21, 0x29), (0x4C, 0xB4), (0x200, 0x3E00))


SCRIPT = os.path.join(ROOT, "tests", "script_events.txt")
POTS = {0: (0x10, 0x72), 1: (0xD0, 0x72), 2: (0x72, 0x10), 3: (0x72, 0xD0)}  # left, right, up, down: $11, $12


def read_script():
    keys, sticks, end, pokes = [], [], 0, []
    for line in open(SCRIPT):
        part = line.split()
        if part and part[0] == "K":
            keys.append((int(part[1]), part[2]))
        elif part and part[0] == "S":
            sticks.append((int(part[1]), int(part[2])))
        elif part and part[0] == "P":
            pokes.append((int(part[1]), int(part[2], 16), int(part[3], 16)))
        elif part and part[0] == "E":
            end = int(part[1])
    return keys, sticks, end, pokes


def script_commands(keys, sticks, end, pokes):
    c = []
    for frame in sorted(set(p[0] for p in pokes)):
        c.append('bx -n "pc=$85D1 and @frame=%d" "%s"' % (frame, "; ".join("e %x %02x" % p[1:] for p in pokes if p[0] == frame)))
    for i, (frame, code) in enumerate(keys):
        if (frame, code) != (700, "0C"):  # START at 700 is already there
            c.append('bx "pc=$85D1 and @frame>=%d and @t%d=$00" "r @t%d $01; r a %s; r pc 85e5; g"' % (frame, 3 + i, 3 + i, code))
    for (frame, direction), following in zip(sticks, sticks[1:] + [(end + 100, -1)]):
        if direction >= 0:
            c.append('bx -n "pc=$85D1 and @frame>=%d and @frame<%d" "e 11 %02x; e 12 %02x"' % ((frame, following[0]) + POTS[direction]))
    return c


def commands(last, clear, dumps=(), window=None, script=None):
    W = A.WORK
    c = [".logopen " + os.path.join(W, "log.txt"),
         'bx "pc=$85D1 and @frame>=700 and @t0=$00" "r @t0 $01; r a 0c; r pc 85e5; g"']
    # more keys before START: CAPTURE_KEYS="400:0A,..." (frame:code), each entered at the first deferred handler from that frame (the `*` key
    # chooses two players on the title menu)
    for i, item in enumerate(k for k in os.environ.get("CAPTURE_KEYS", "").split(",") if k):
        frame, code = item.split(":")
        c.append('bx "pc=$85D1 and @frame>=%s and @t%d=$00" "r @t%d $01; r a %s; r pc 85e5; g"' % (frame, 3 + i, 3 + i, code))
    if script:
        c += script_commands(*script)
    if clear:
        c += ['bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"',
              'bx -n "pc=$85D1 and @frame>=1285 and @t1=$01" "r @t1 $02; e 3e 01; e 3c 03"']
    per_frame = "? @frame; " + "; ".join(".crc %X L%X" % r for r in RANGES)
    for n in dumps:  # the whole RAM at these frames, `ram_<frame>.bin` in the work directory (the same breakpoint as the checksums)
        c.append('bx -n "pc=$85D1 and @frame=%d" ".writemem %s 0 L4000; %s"' % (n, os.path.join(W, "ram_%d.bin" % n), per_frame))
    if window:  # the bytes themselves (zero page, screen, player/missile memory) as the debugger prints them, in the same breakpoint
        per_frame = per_frame + "; db 0 L100; db C00 L400; db 2300 L500"
    skip = "".join(" and @frame!=%d" % n for n in dumps)
    # `bx -n` (a breakpoint that runs its commands without stopping the machine), like the pokes: with a stopping breakpoint the START key and the
    # scripted pokes of the same address took effect some frames later than the timing captures show (`tools/capture_timing.py`)
    c += ['bx -n "pc=$85D1 and @frame>=250%s" "%s"' % (skip, per_frame),
          'bx "pc=$85D1 and @frame>=%d" ".logclose; .writemem %s 0 L1"' % (last, os.path.join(W, "done.flag")), "g"]
    return c


def parse(text):
    frames = {}
    for block in re.split(r"@frame = ", text)[1:]:
        number = int(block.split()[0])
        crcs = re.findall(r"CRC-32\s+\$([0-9A-F]{8})", block)
        if len(crcs) == len(RANGES):
            frames[number] = crcs
    return frames


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    name, last, clear = argv[1], int(argv[2]), len(argv) > 3 and argv[3] == "clear2"
    window = None
    script = None
    if len(argv) > 3 and argv[3] == "script":
        script = read_script()
        last = script[2]
    if len(argv) > 4 and argv[4] == "bytes":
        window = (int(argv[5]), int(argv[6]))
        dumps = []
    else:
        dumps = [int(a) for a in argv[4:]]
    ok = A.run(commands(last, clear, dumps, window, script), A.WORK, timeout=3000)
    if window:
        text = open(os.path.join(A.WORK, "log.txt"), errors="replace").read()
        out = []
        for block in re.split(r"@frame = ", text)[1:]:
            number = int(block.split()[0])
            data = bytearray()
            for m in re.finditer(r"^([0-9A-F]{4}):((?: [0-9A-F]{2}){1,16})", block, re.M):
                data += bytes(int(x, 16) for x in m.group(2).split())
            if len(data) == 0x100 + 0x400 + 0x500 and window[0] <= number <= window[1]:
                out.append("B;%d;%s" % (number, data.hex()))
        os.makedirs(OUT, exist_ok=True)
        open(os.path.join(OUT, "bytes_%s.txt" % name), "w", newline=chr(10)).write(chr(10).join(out) + chr(10))
        print(name, len(out), "frames of bytes")
        return 0
    for n in dumps:
        src = os.path.join(A.WORK, "ram_%d.bin" % n)
        if os.path.exists(src):
            os.makedirs(OUT, exist_ok=True)
            open(os.path.join(OUT, "ram_%s_%d.bin" % (name, n)), "wb").write(open(src, "rb").read())
    text = open(os.path.join(A.WORK, "log.txt"), errors="replace").read()
    frames = parse(text)
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "frames_%s.txt" % name), "w", newline=chr(10)) as f:
        for n in sorted(frames):
            f.write("F;%d;%s" % (n, ";".join(frames[n])) + chr(10))
    print(name, "ok" if ok else "TIMEOUT", len(frames), "frames")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
