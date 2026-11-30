#!/usr/bin/env python3
"""Breakpoint catalogue and debugger configuration (Stage 54).

The catalogue is built from the static results: the functions of Step 21, the names of Step 22/24-27
(tools/annotations.py), the variables of Step 24 and a few instruction-level points.  Every entry
becomes a non-stopping tracepoint (`bt` for code, `bta` for memory writes) so that a run logs one
line per hit with the frame number.

Usage: python -I tools/breakpoints.py [--list] [--emit FILE] [--check]
  --list   print the catalogue          --emit  write the debugger commands (local file)
  --check  static validation of every entry (address is an instruction start / a known variable)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import functions as F  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()


def off(a):
    if 0x4000 <= a < 0x8000:
        return (a - 0x4000) & 0x1FFF
    if 0x8000 <= a < 0xC000:
        return 0x2000 + ((a - 0x8000) & 0x1FFF)
    return None


def aliases(a):
    return (a, a ^ 0x2000) if 0x4000 <= a < 0xC000 else (a,)


# instruction-level points (address, name, why)
INSTR = [
    (0x840C, "ClearZeroPageStore", "the store inside the loop that clears zero page $20-$FF (F-156)"),
    (0x85EF, "KeyAccepted", "the key handler accepts a key (debounce passed): INC KeyEvents"),
    (0x85F1, "KeyStored", "KeyCode is stored: A is the translated key"),
    (0x9A4D, "RandomTableRead", "LDA Start,Y: the program's own code used as a random table (F-191)"),
    (0x8536, "PassCounterInc", "INC PassCounter: one main-loop pass done (F-159)"),
    (0x850B, "MainLoopWait", "the frame-pacing wait loop on FrameWait (F-089): HOT, about 1,000 hits per frame, off by default"),
]
HOT = {0x850B}
# memory watch points: (variable base, length) from the named game variables
WATCH = ["TitleState", "TwoPlayerFlag", "GameLevel", "CurrentPlayer", "PlayerLives", "ExtraLifeAwarded", "PauseFlag",
         "ScoreAdd", "ActorY", "ActorX", "ActorDir", "GhostMode", "KeyCode", "KeyEvents"]


def functions():
    rom = ROM
    fj, cfg, ins = F.build(rom)
    return sorted(f["entry"] for f in fj["functions"]), ins


def catalogue():
    ents, ins = functions()
    cat = []
    handlers = {0x8386, 0x85D1, 0x85E5, 0x85CB, 0x751C, 0x854F, 0x85A2}
    for e in ents:
        nm = A.CODE_NAMES.get(e, (None,))[0]
        group = "entry" if e in handlers else ("named" if nm else "function")
        cat.append({"group": group, "kind": "pc", "addr": e, "name": nm or "F%04X" % e, "len": 1})
    for a, nm, why in INSTR:
        cat.append({"group": "instr", "kind": "pc", "addr": a, "name": nm, "len": 1, "why": why})
    for nm in WATCH:
        hit = [(a, v) for a, v in A.GAME_ZP.items() if v[0] == nm]
        if not hit:
            continue
        a, v = hit[0]
        cat.append({"group": "watch", "kind": "write", "addr": a, "name": nm, "len": v[1]})
    for lo, n, nm in (("AUDF1", 8, "AudioRegisters"),):
        cat.append({"group": "watch", "kind": "write", "addr": 0xE800, "name": nm, "len": 8})
    return cat


def commands(cat, groups=None, skip=HOT):
    out = []
    for c in cat:
        if groups and c["group"] not in groups:
            continue
        if c["addr"] in skip:
            continue
        if c["kind"] == "pc":
            for a in aliases(c["addr"]):
                out.append('bt -q %X "P %s %%d" @frame' % (a, c["name"]))
        else:
            L = " L%X" % c["len"] if c["len"] > 1 else ""
            out.append('bta -q w %X%s "W %s [%%04X]=%%02X pc=%%04X f=%%d" address value pc @frame' % (c["addr"], L, c["name"]))
    return out


def check():
    cat = catalogue()
    ents, ins = functions()
    starts = {off(i["addr"]) for i in ins}
    res = []
    bad = [c["name"] for c in cat if c["kind"] == "pc" and off(c["addr"]) not in starts]
    res.append(("every code breakpoint is on an instruction start", not bad, "%d code points, bad %s" % (sum(c["kind"] == "pc" for c in cat), bad)))
    fe = {c["addr"] for c in cat if c["group"] in ("entry", "named", "function")}
    res.append(("all %d static function entries are covered" % len(ents), fe == set(ents), "%d entries" % len(fe)))
    wr = [c for c in cat if c["kind"] == "write"]
    bad = [c["name"] for c in wr if not (c["addr"] < 0x100 and c["addr"] >= 0x20 or c["addr"] == 0xE800)]
    res.append(("every memory watch is a named game variable or the audio registers", not bad and len(wr) >= 10, "%d watches %s" % (len(wr), bad)))
    names = [c["name"] for c in cat]
    res.append(("names are unique", len(names) == len(set(names)), "%d names" % len(names)))
    cmds = commands(cat)
    want = sum((len(aliases(c["addr"])) if c["kind"] == "pc" else 1) for c in cat if c["addr"] not in HOT)
    res.append(("the generated command list has one tracepoint per alias (hot points excluded)", len(cmds) == want, "%d commands" % len(cmds)))
    return res


def main(argv):
    cat = catalogue()
    if "--list" in argv:
        for c in cat:
            print("%-8s %-5s $%04X L%-2d %s" % (c["group"], c["kind"], c["addr"], c["len"], c["name"]))
    if "--emit" in argv:
        path = argv[argv.index("--emit") + 1]
        open(path, "w", newline="\n").write("\n".join(commands(cat)) + "\n")
        print("wrote", path)
    if "--check" in argv:
        fail = 0
        for n, ok, t in check():
            print(("PASS " if ok else "FAIL ") + n + " :: " + t)
            fail += not ok
        print("RESULT:", "PASS" if not fail else "FAIL")
        return 1 if fail else 0
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
