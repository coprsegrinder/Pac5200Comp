#!/usr/bin/env python3
"""Stage 78, Step 56: when the original runs what: checkpoints of the CPU's program with the frame, scan line and cycle.

For the timing shadow (`pm::hw::Shadow`): Altirra (muted) runs the game from power-on with START pressed at frame 700 (the key
handler entered at the vertical blank, as in the other captures) and the debugger logs, every time the CPU reaches one of the
checkpoint addresses, `T <address> f=<frame> v=<scan line> h=<cycle>`; the state at the hand-over (`$8387`) and ANTIC's DMA
map of a few frames are dumped too. Output `analysis/step56/timing_<name>.log` (local, ADR-0001).
Usage: python -I tools/capture_timing.py <name> <last frame> [clear2] [checkpoint addresses in hex...]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_run as A  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "analysis", "step56")
# the firmware's NMI and vertical blank, the game's handlers, the main loop, the pass and its main steps, the ghost targets, RANDOM
DEFAULT = ["FCA2", "FCB8", "85D1", "850F", "854F", "85A2", "751C", "87D3", "885C", "89FC", "9A06", "9A47", "9A4A", "8386", "7200", "7228", "72A9", "73A6", "73B4"]


def main(argv):
    name, last = argv[1], int(argv[2])
    clear = "clear2" in argv[3:]
    points = [a for a in argv[3:] if a != "clear2"] or DEFAULT
    W = A.WORK
    cmds = [".logopen " + os.path.join(W, "log.txt"),
            'bx "pc=$85D1 and @frame>=700 and @t0=$00" "r @t0 $01; r a 0c; r pc 85e5; g"']
    # more keys before START: CAPTURE_KEYS="400:0A,..." (frame:code), each entered at the first deferred handler from that frame (the `*` key
    # chooses two players on the title menu)
    for i, item in enumerate(k for k in os.environ.get("CAPTURE_KEYS", "").split(",") if k):
        frame, code = item.split(":")
        cmds.append('bx "pc=$85D1 and @frame>=%s and @t%d=$00" "r @t%d $01; r a %s; r pc 85e5; g"' % (frame, 3 + i, 3 + i, code))
    if clear:  # the two scripted board clears of tools/dynamic.py (the intermission follows the second)
        cmds.insert(2, 'bx -n "pc=$85D1 and @frame>=1285 and @t1=$01" "r @t1 $02; e 3e 01; e 3c 03"')
        cmds.insert(2, 'bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"')
    for p in points:
        cmds.append('bt -q %s "T %s f=%%d v=%%d h=%%d" @frame @vpos @hpos' % (p, p))
    if "9A4A" in points:  # the value the game read from RANDOM: the accumulator after `LDA $E80A` at $9A47
        cmds.append('bt -q 9A4A "R %02X f=%d v=%d h=%d" @a @frame @vpos @hpos')
    cmds += ['bx "pc=$85D3 and @frame>=%d" ".logclose; .writemem %s 0 L1"' % (last, os.path.join(W, "done.flag")), "g"]
    ok = A.run(cmds, W, timeout=3000)
    os.makedirs(OUT, exist_ok=True)
    data = open(os.path.join(W, "log.txt"), errors="replace").read()
    open(os.path.join(OUT, "timing_%s.log" % name), "w", newline=chr(10)).write(data)
    print(name, "ok" if ok else "TIMEOUT", data.count(chr(10)), "lines")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
