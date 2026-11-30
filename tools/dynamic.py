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

OUT = os.path.join(ar.ROOT, "analysis", os.environ.get("PM_STEP", "step29"))  # Step 28 runs: PM_STEP=step28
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


KEY_START, KEY_PAUSE, KEY_RESET, KEY_PLAYERS, KEY_LEVEL = 0x0C, 0x0D, 0x0E, 0x0A, 0x0B


def press(slot, frame, code):
    """Command that delivers a key to the game's keyboard handler `$85E5` in the first frame >= `frame`.

    The firmware's keyboard interrupt is not run (its decode is static code); instead the game's
    deferred vertical-blank entry `$85D1` is replaced once by a call of the key handler with the
    translated key in A.  The handler returns through the interrupt exit, so that frame's own
    vertical-blank handler does not run (documented in docs/runtime-inspection.md).  `slot` is the
    debugger temporary (0-9) that marks the press as done.
    """
    return ('bx "pc=$85D1 and @frame>=%d and @t%d=0" "r @t%d 1; r a %02x; r pc 85e5; g"'
            % (frame, slot, slot, code))


def regtrace_commands():
    """Entry tracepoints on every function with a static JSR site, and return tracepoints after every JSR site.

    The registers A, X, Y, P, S are logged at both; the two are paired afterwards by function and stack
    pointer.  (The one-shot `bt ... --` form was tried first and mispaired consecutive calls of one function.)
    """
    ents, ins = static_functions()
    out = []
    fmt = "%02X %02X %02X %02X %02X"
    args = "@frame @a x y p s"
    for e in sorted({i["target"] for i in ins if i["kind"] == "jsr"}):
        for a in aliases(e):
            out.append('bt -q %X "E %04X %%d %s" %s' % (a, e, fmt, args))
    for i in ins:
        if i["kind"] == "jsr":
            for a in aliases(i["addr"] + 3):
                out.append('bt -q %X "X %04X %04X %%d %s" %s' % (a, i["target"], i["addr"], fmt, args))
    return out


def scenario(frame, presses, setup, stop, tag, timeout=None):
    """Run to `frame` with scripted key presses [(frame, code), ...]."""
    pre = [press(i, f, c) for i, (f, c) in enumerate(presses)]
    return run_to(frame, setup + pre if False else pre + setup, stop, tag, timeout or 100 + frame // 15)


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what == "snap":
        print(snap(int(sys.argv[2])))
    elif what == "entry":
        print(entry())
    elif what == "bpfire":
        import breakpoints as B
        frame = int(sys.argv[2]) if len(sys.argv) > 2 else 900
        print(scenario(frame, [(700, KEY_START)], B.commands(B.catalogue()), ["? @frame"], "bpfire", 200 + frame // 4))
    elif what == "regs":
        frame = int(sys.argv[2]) if len(sys.argv) > 2 else 1500
        print(scenario(frame, [(700, KEY_START)], regtrace_commands(), ["? @frame"], "regs", 300 + frame // 3))
    elif what == "dumps":
        w = ar.WORK
        for fr in (900, 1200, 1800, 2500):
            print(fr, scenario(fr, [(700, KEY_START)], [], ["? @frame", ".antic", ".gtia", ".pokey", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin")],
                               "scn%d" % fr))
    elif what == "play":
        w = ar.WORK
        print(scenario(2500, [(700, KEY_START)], [".pathrecord on", "hme on"],
                       [".pathdump " + ar.q(w + "/paths.txt"), "? @frame", "hma 0 L4000", "hma 4000 L8000", "hma C000 L4000"], "play"))
    elif what in ("paths", "heat", "calls", "hw"):
        print({"paths": paths, "heat": heat, "calls": calls, "hw": hwwrites}[what]())
    elif what == "all":
        print(entry())
        for fr in (2, 100, 255, 300, 600, 1200):
            print(fr, snap(fr))
