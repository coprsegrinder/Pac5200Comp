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
    number of the press (0, 1, ...): the debugger temporary @t0 counts the presses done, so presses must be given in frame order.
    """
    return ('bx "pc=$85D1 and @frame>=%d and @t0=$%02X" "r @t0 $%02X; r a %02x; r pc 85e5; g"'
            % (frame, slot, slot + 1, code))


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


POT_CENTRE, POT_LOW, POT_HIGH = 0x72, 0x20, 0xC0
# A run with key injection must also contain one memory-access tracepoint.  Without it, Altirra (4.40) runs the
# injected START differently (the game starts half-initialised: no lives, key event not consumed); with any
# access breakpoint, or with a code tracepoint that never fires, the outcome differs (tested: T-163).  The
# reference watch is the frame-pacing flag, which the main loop writes once per pass.
REFWATCH = 'bta -q w 4A L1 "Z %04X %02X %04X %d" address value pc @frame'


def stick(first, last, px, py, port=0):
    """Hold the controller's analog stick (pot values) from frame `first` up to `last` (exclusive).

    The firmware copies the pots into PADDL0..3 (`$11-$14`) before the game's vertical-blank handler;
    the debugger overwrites the two bytes of the port at every `$85D1` entry, so the game's main loop
    reads the injected value (see docs/input-output.md).  Centre is `$72`; the game's decode uses `$40` and `$A0`.
    """
    return ('bx -n "pc=$85D1 and @frame>=%d and @frame<%d" "e %02x %02x; e %02x %02x"'
            % (first, last, 0x11 + 2 * port, px, 0x12 + 2 * port, py))


def scenario(frame, presses, setup, stop, tag, timeout=None, sticks=()):
    """Run to `frame` with scripted key presses [(frame, code), ...]."""
    pre = [press(i, f, c) for i, (f, c) in enumerate(presses)]
    pre += [stick(a, b, x, y) for (a, b, x, y) in sticks]
    if presses:
        pre.append(REFWATCH)
    return run_to(frame, pre + setup, stop, tag, timeout or 100 + frame // 15)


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
    elif what in ("ioscn", "life", "keys"):
        import breakpoints as B
        w = ar.WORK
        stop = ["? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin"), ".antic", ".gtia", ".pokey"]
        hw = ['bta -q w C000 L8 "H %04X %02X %04X %d" address value pc @frame',
              'bta -q w E800 L8 "H %04X %02X %04X %d" address value pc @frame']
        zp = ['bta -q w %s "Z %%04X %%02X %%04X %%d" address value pc @frame' % a
              for a in ("21 L29", "4C L92", "DF L21", "202A L6", "2047 L6")]
        sticks = [(1000, 1200, 0x20, 0x72), (1200, 1400, 0xC0, 0x72), (1400, 1600, 0x72, 0x20), (1600, 1800, 0x72, 0xC0)]
        if what == "ioscn":
            setup = B.commands(B.catalogue(), groups=("named", "instr", "watch")) + hw
            print(scenario(2000, [(700, KEY_START)], setup, stop, "ioscn", 500, sticks))
        elif what == "life":
            print(scenario(4500, [(700, KEY_START)], zp + hw, stop, "life", 900))
        else:
            pr = [(400, KEY_PLAYERS), (440, KEY_PLAYERS), (480, KEY_LEVEL), (500, KEY_LEVEL), (520, KEY_LEVEL), (540, KEY_LEVEL),
                  (560, KEY_LEVEL), (580, KEY_LEVEL), (600, KEY_LEVEL), (620, KEY_LEVEL), (700, KEY_START), (1100, KEY_PAUSE),
                  (1200, KEY_PAUSE), (1500, KEY_RESET)]
            keyw = ['bta -q w %s "Z %%04X %%02X %%04X %%d" address value pc @frame' % a for a in ("21 L3", "79 L1", "63 L10", "F1 L3")]
            print(scenario(1800, pr, keyw, stop, "keys", 500))
    elif what in ("corr", "twop", "lvl"):
        w = ar.WORK
        zp = ['bta -q w %s "Z %%04X %%02X %%04X %%d" address value pc @frame' % a
              for a in ("21 L29", "4C L92", "DE L22", "202A L6", "2039 L6", "2047 L6")]
        stop = ["? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin")]
        if what == "corr":
            sticks = [(1000, 1200, 0x20, 0x72), (1200, 1400, 0xC0, 0x72), (1400, 1600, 0x72, 0x20), (1600, 1800, 0x72, 0xC0),
                      (1800, 2000, 0x20, 0x72), (2000, 2200, 0x72, 0x20), (2200, 2400, 0xC0, 0x72), (2400, 2600, 0x72, 0xC0)]
            print(scenario(2600, [(700, KEY_START)], regtrace_commands() + zp, stop, "corr", 900, sticks))
        elif what == "twop":
            print(scenario(3600, [(400, KEY_PLAYERS), (700, KEY_START)], [".pathrecord on"] + zp, stop + [".pathdump " + ar.q(w + "/paths.txt")], "twop", 900))
        else:
            pr = [(400, KEY_LEVEL), (440, KEY_LEVEL), (480, KEY_LEVEL), (700, KEY_START)]
            print(scenario(2500, pr, [".pathrecord on"] + zp, stop + [".pathdump " + ar.q(w + "/paths.txt")], "lvl", 800))
    elif what == "clear":
        w = ar.WORK
        zp = ['bta -q w %s "Z %%04X %%02X %%04X %%d" address value pc @frame' % a
              for a in ("21 L29", "4C L92", "DE L22", "202A L6", "2039 L6", "2047 L6")]
        # scripted edge case: make the dot counter one short of a cleared board ($3E:$3C = $0103; the board is
        # cleared when the counter reaches $0104, F-240), then let the player eat the next dot
        force = 'bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"'
        print(scenario(4200, [(700, KEY_START)], [force, ".pathrecord on"] + zp,
                       ["? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin"), ".pathdump " + ar.q(w + "/paths.txt")], "clear", 1200))
    elif what == "clear2":
        w = ar.WORK
        zp = ['bta -q w %s "Z %%04X %%02X %%04X %%d" address value pc @frame' % a
              for a in ("21 L29", "4C L92", "DE L22", "202A L6", "2039 L6", "2047 L6")]
        # two scripted board clears: the second one in the board that follows the first
        f1 = 'bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"'
        f2 = 'bx -n "pc=$85D1 and @frame>=1285 and @t1=$01" "r @t1 $02; e 3e 01; e 3c 03"'
        print(scenario(3400, [(700, KEY_START)], [f1, f2, ".pathrecord on"] + zp,
                       ["? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin"), ".pathdump " + ar.q(w + "/paths.txt")], "clear2", 1200))
    elif what == "seq":
        w = ar.WORK
        f1 = 'bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"'
        f2 = 'bx -n "pc=$85D1 and @frame>=1285 and @t1=$01" "r @t1 $02; e 3e 01; e 3c 03"'
        hw = ['bta -q w E800 L8 "H %04X %02X %04X %d" address value pc @frame',
              'bta -q w 231E L1 "Z %04X %02X %04X %d" address value pc @frame',
              'bt -q 73E3 "S %d"  @frame']
        print(scenario(2100, [(700, KEY_START)], [f1, f2] + hw, ["? @frame"], "seq", 900))
    elif what in ("init1", "init2"):
        # Stage 61: the machine state at the first arrival at the main loop `$850B` after the firmware hand-over (init1)
        # or after START from the title screen (init2); all hardware writes by every instruction on the way
        w = ar.WORK
        fresh()
        hw = ['bta -q w C000 L20 "H %04X %02X %04X %d %d" address value pc @frame @cclk',
              'bta -q w D400 L10 "H %04X %02X %04X %d %d" address value pc @frame @cclk',
              'bta -q w E800 L10 "H %04X %02X %04X %d %d" address value pc @frame @cclk']
        stop = ["? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin"), ".antic", ".gtia", ".pokey", ".logclose", ar.finish(w)]
        pre = []
        cond = "pc=$850B and @frame>=255"
        if what == "init2":
            pre = [press(0, 700, KEY_START), REFWATCH]
            cond = "pc=$850B and @frame>=701"
        cmds = [".logopen " + ar.q(w + "/log.txt")] + pre + hw + ['bx "%s" "%s"' % (cond, "; ".join(stop)), "g"]
        ok = ar.run(cmds, w, 200)
        print(collect(what) if ok else None)
    elif what == "cycles":
        # Stage 62: where every main-loop pass starts and ends (frame and CPU cycle); START at 700, two scripted board clears
        w = ar.WORK
        f1 = 'bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"'
        f2 = 'bx -n "pc=$85D1 and @frame>=1285 and @t1=$01" "r @t1 $02; e 3e 01; e 3c 03"'
        tp = ['bt -q 8511 "B %d %d" @frame @cclk']
        for a in (0x8523, 0x853F, 0x8547, 0x854C):
            tp.append('bt -q %X "E%X %%d %%d" @frame @cclk' % (a, a))
        print(scenario(2200, [(700, KEY_START)], [f1, f2] + tp, ["? @frame"], "cycles", 1500))
    elif what in ("replay", "replay2"):
        # Stage 63/64: RAM images at two consecutive firmware vertical-blank entries (the state before and after one
        # main-loop pass) for four places in a game with stick input, plus every hardware write with its frame
        w = ar.WORK
        sticks = [(1000, 1200, 0x20, 0x72), (1200, 1400, 0xC0, 0x72), (1400, 1600, 0x72, 0x20), (1600, 1800, 0x72, 0xC0)]
        places = (1100, 1250, 1500, 1700)
        last = 1800
        if what == "replay2":
            sticks += [(1800, 2000, 0x20, 0x72), (2000, 2200, 0x72, 0x20), (2200, 2400, 0xC0, 0x72), (2400, 2600, 0x72, 0xC0)]
            places = (1950, 2100, 2300, 2500)
            last = 2650
        setup = ['bt -q FCB8 "V %d" @frame',
                 'bta -q w C000 L20 "H %04X %02X %04X %d" address value pc @frame',
                 'bta -q w D400 L10 "H %04X %02X %04X %d" address value pc @frame',
                 'bta -q w E800 L10 "H %04X %02X %04X %d" address value pc @frame']
        for k, n in enumerate(places):
            fl, fr = 2 + 2 * k, 3 + 2 * k
            setup.append('bx -n "pc=$FCB8 and @frame>=%d and @t%d=$00" "r @t%d $01; r @t%d @frame; .writemem %s 0 L4000"'
                         % (n, fl, fl, fr, ar.q(w + "/ram_%da.bin" % k)))
            setup.append('bx -n "pc=$FCB8 and @t%d=$01 and @frame>@t%d" "r @t%d $02; .writemem %s 0 L4000"'
                         % (fl, fr, fl, ar.q(w + "/ram_%db.bin" % k)))
        print(scenario(last, [(700, KEY_START)], setup, ["? @frame"], what, 1200, sticks))
    elif what == "raster":
        # Stage 64: every write to GTIA/ANTIC with the frame and the ANTIC vertical position (title screen and play)
        setup = ['bta -q w C000 L20 "R %04X %02X %04X %d %d" address value pc @frame vpos',
                 'bta -q w D400 L10 "R %04X %02X %04X %d %d" address value pc @frame vpos']
        print(scenario(1110, [(700, KEY_START)], setup, ["? @frame"], "raster", 900))
    elif what == "pellet":
        # Stage 66, scripted pokes (labelled): put the player one pixel right of the bottom-left power pellet, moving left, then
        # (while the ghosts are frightened) move ghost 0 onto the player; every other step is the game's own code
        w = ar.WORK
        zp = ['bta -q w %s "Z %%04X %%02X %%04X %%d" address value pc @frame' % a
              for a in ("21 L29", "4C L92", "DE L22", "202A L6", "2039 L6", "2047 L6")]
        p1 = 'bx -n "pc=$85D1 and @frame>=1000 and @t1=$00" "r @t1 $01; e 6c 3b; e 67 a4; e 71 04; e 52 00"'
        p2 = 'bx -n "pc=$85D1 and @frame>=1060 and @t1=$01" "r @t1 $02; e 68 3a; e 63 a4"'
        tp = ['bt -q %X "P %%X %%%%d" @frame' % a if False else 'bt -q %X "P %X %%d" @frame' % (a, a) for a in (0x8FEA, 0x903B, 0x903F, 0x905C, 0x967B, 0x99B1)]
        print(scenario(1500, [(700, KEY_START)], [p1, p2, ".pathrecord on"] + tp + zp,
                       ["? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin"), ".pathdump " + ar.q(w + "/paths.txt")], "pellet", 900))
    elif what == "realkeys":
        # Step 35: real window keystrokes; the key handler's trace gives the translated key and KBCODE of every call
        w = ar.WORK
        fresh()
        cand = ['1', 'F2', '5', 'NUM*', '6', '0', '2', 'F4', '3', '4']
        keys = [(9 + 1.8 * i, k, 0.15) for i, k in enumerate(cand)]
        cmds = [".logopen " + ar.q(w + "/log.txt"), 'bt -q 85E5 "K %d %02X %02X %d" @frame @a db($e809) db($4b)',
                'bx "pc=$FCB8 and @frame>=%d" "? @frame; .logclose; %s"' % (1500, ar.finish(w)), "g"]
        ok = ar.run(cmds, w, 120, keys=keys)
        print(collect("realkeys") if ok else None)
    elif what == "fw":
        w = ar.WORK
        setup = ['bta -q w 0 L100 "Z %04X %02X %04X %d" address value pc @frame',
                 'bta -q w 100 L200 "S %04X %02X %04X %d" address value pc @frame']
        for name, a in (("NMI", 0xFCA2), ("IRQ", 0xFC03), ("VBI", 0xFCB8), ("KBD", 0xFD02), ("RESET", 0xFD23), ("DLIDEF", 0xFEA1)):
            setup.append('bt -q %X "F %s %%d" @frame' % (a, name))
        print(scenario(900, [(700, KEY_START)], [".pathrecord on"] + setup, ["? @frame", ".pathdump " + ar.q(w + "/paths.txt")], "fw", 500))
    elif what == "probe":
        w = ar.WORK
        sticks = [(1000, 1200, 0x20, 0x72), (1200, 1400, 0xC0, 0x72), (1400, 1600, 0x72, 0x20), (1600, 1800, 0x72, 0xC0)]
        watch = ['bta -q w %s "Z %%04X %%02X %%04X %%d" address value pc @frame' % a for a in ("E0 L10", "63 L5", "68 L5", "6D L5")]
        print(scenario(1900, [(700, KEY_START)], watch, ["? @frame", ".writemem %s 0 L4000" % ar.q(w + "/ram.bin")], "probe", 400, sticks))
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
