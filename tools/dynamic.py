#!/usr/bin/env python3
"""Dynamic observation of the original game in Altirra (Stages 51-53).

Builds on tools/altirra_run.py.  Experiments (results go to analysis/step28/, local only):
  snap FRAME     cold boot, stop at the firmware's vertical-blank entry of that frame, dump the
                 16 KB of RAM, the CPU registers and the ANTIC/GTIA/POKEY state
  entry          find the first instruction fetched from the cartridge (the game entry state)
Usage: python -I tools/dynamic.py snap 600 | entry | all
"""
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_run as ar  # noqa: E402

OUT = os.path.join(ar.ROOT, "analysis", "step28")
VBI = "$FCB8"  # firmware vertical-blank entry (the default VVBLKI target)


def fresh():
    os.makedirs(ar.WORK, exist_ok=True)
    for f in os.listdir(ar.WORK):
        try:
            os.remove(os.path.join(ar.WORK, f))
        except OSError:
            pass


def collect(tag):
    dst = os.path.join(OUT, tag)
    os.makedirs(dst, exist_ok=True)
    for f in os.listdir(ar.WORK):
        if f not in (ar.SENTINEL,):
            shutil.copy(os.path.join(ar.WORK, f), os.path.join(dst, f))
    return dst


def snap(frame, tag=None, extra=None):
    """Stop at the VBI entry of the given frame; dump RAM and chip state."""
    fresh()
    w = ar.WORK
    stop = ["r", "? @frame", ".antic", ".gtia", ".pokey", ".vectors",
            ".writemem %s 0 L4000" % ar.q(w + "/ram.bin"), ".logclose", ar.finish(w)]
    if extra:
        stop = extra + stop
    cmds = [".logopen " + ar.q(w + "/log.txt"),
            'bx "pc=%s and @frame>=%d" "%s"' % (VBI, frame, "; ".join(stop)), "g"]
    ok = ar.run(cmds, w, 60 + frame // 20)
    return collect(tag or "snap%d" % frame) if ok else None


def entry(tag="entry"):
    """First instruction fetched from the cartridge window (the game's entry state)."""
    fresh()
    w = ar.WORK
    stop = ["r", ".echo frame:", "? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin"),
            ".logclose", ar.finish(w)]
    cmds = [".logopen " + ar.q(w + "/log.txt"),
            'bx "pc>=$8000 and pc<$C000" "%s"' % "; ".join(stop), "g"]
    ok = ar.run(cmds, w, 60)
    return collect(tag) if ok else None


def run_to(frame, setup, stop, tag, timeout=None):
    """Cold boot with `setup` commands, run to the first VBI at/after `frame`, then `stop` commands."""
    fresh()
    w = ar.WORK
    cmds = [".logopen " + ar.q(w + "/log.txt")] + setup + [
        'bx "pc=%s and @frame>=%d" "%s"' % (VBI, frame, "; ".join(stop + [".logclose", ar.finish(w)])), "g"]
    ok = ar.run(cmds, w, timeout or 90 + frame // 10)
    return collect(tag) if ok else None


def paths(frame=1200, tag="paths"):
    """Path recording from reset: every executed instruction."""
    w = ar.WORK
    return run_to(frame, [".pathrecord on"], [".pathdump " + ar.q(w + "/paths.txt"), "? @frame"], tag)


def heat(frame=1200, tag="heat"):
    """Heat map from reset: the address ranges read and written by the CPU."""
    return run_to(frame, ["hme on"], ["? @frame", "hma 0 L4000", "hma 4000 L8000", "hma C000 L4000"], tag)


def static_functions():
    import functions as F
    rom = open(ar.CART, "rb").read()
    fj, cfg, ins = F.build(rom)
    return sorted(f["entry"] for f in fj["functions"]), ins


def aliases(a):
    """The two CPU addresses that show the same ROM byte ($4000/$6000 and $8000/$A000 windows)."""
    if 0x4000 <= a < 0x8000:
        return (a, a ^ 0x2000)
    if 0x8000 <= a < 0xC000:
        return (a, a ^ 0x2000)
    return (a,)


def calls(frame=420, tag="calls"):
    """A line for every entry of a subroutine: frame, entry, return address read from the stack."""
    ents, _ = static_functions()
    setup = []
    for e in ents:
        for a in aliases(e):
            setup.append('bt -q %X "C %04X %%04X %%d" dw(s+$101) @frame' % (a, a))
    return run_to(frame, setup, ["? @frame"], tag)


def hwwrites(first=300, last=330, tag="hw"):
    """Every CPU write to the GTIA/ANTIC/POKEY ranges (frame, register, value, writing PC)."""
    setup = ['bta -q w %s L100 "H %%04X %%02X %%04X %%d" address value pc @frame' % lo
             for lo in ("C000", "D400", "E800")]
    return run_to(last, setup, ["? @frame"], tag)


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what == "snap":
        print(snap(int(sys.argv[2])))
    elif what == "entry":
        print(entry())
    elif what in ("paths", "heat", "calls", "hw"):
        print({"paths": paths, "heat": heat, "calls": calls, "hw": hwwrites}[what]())
    elif what == "all":
        print(entry())
        for fr in (2, 100, 255, 300, 600, 1200):
            print(fr, snap(fr))
