#!/usr/bin/env python3
"""Compare the Altirra runs (tools/dynamic.py, analysis/step28/) with the static findings (Stages 51-53).

Usage: python -I tools/dynamic_check.py [--check]
Reads the local run results; run `python -I tools/dynamic.py all` first (needs Altirra).
`--check` prints one PASS/FAIL line per property and exits 1 on a failure.
"""
import os
import re
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import functions as F  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "analysis", "step28")
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()


def off(a):
    """File offset of a CPU address in the two 8 KB chips (windows $4000/$6000 and $8000/$A000)."""
    if 0x4000 <= a < 0x8000:
        return (a - 0x4000) & 0x1FFF
    if 0x8000 <= a < 0xC000:
        return 0x2000 + ((a - 0x8000) & 0x1FFF)
    return None


def log(tag):
    return open(os.path.join(D, tag, "log.txt"), errors="replace").read()


def have(tag, name="log.txt"):
    return os.path.exists(os.path.join(D, tag, name))


fj, cfg, INS = F.build(ROM)
BY_OFF = {}
for i in INS:
    BY_OFF[off(i["addr"])] = i
FUNCS = {off(f["entry"]) for f in fj["functions"]}
JSRS = {}  # offset of a JSR -> target offset
for i in INS:
    if i["kind"] == "jsr":
        JSRS[off(i["addr"])] = off(i["target"])


def parse_paths():
    rows = []
    for l in open(os.path.join(D, "paths", "paths.txt"), errors="replace"):
        m = re.match(r"([0-9A-F]{4}): ((?:[0-9A-F]{2} ?)+)", l)
        if m:
            rows.append((int(m.group(1), 16), bytes.fromhex(m.group(2).replace(" ", ""))))
    return rows


def checks():
    R = []

    def add(name, ok, text):
        R.append((name, ok, text))

    # 1 reproducibility
    a = open(os.path.join(D, "snap600", "ram.bin"), "rb").read()
    b = open(os.path.join(D, "snap600b", "ram.bin"), "rb").read()
    add("two cold boots give identical RAM at frame 600", a == b and len(a) == 16384, "16384 bytes, %d differ" % sum(x != y for x, y in zip(a, b)))

    # 1b one main-loop pass per frame: PassCounter ($DE) advances by the number of frames
    pts = []
    for t_ in ("snap300", "snap600", "snap1200", "snap3000"):
        if have(t_, "ram.bin"):
            m_ = re.search(r"@frame = (\d+)", log(t_))
            pts.append((int(m_.group(1)), open(os.path.join(D, t_, "ram.bin"), "rb").read()[0xDE]))
    okp = len(pts) >= 3 and all((b_[1] - a_[1]) % 256 == (b_[0] - a_[0]) % 256 for a_, b_ in zip(pts, pts[1:]))
    add("PassCounter ($DE) advances exactly one per frame over 2,700 frames", okp, str(pts))

    # 1c variables against the roles found statically (Step 24)
    ram = {t_: open(os.path.join(D, t_, "ram.bin"), "rb").read() for t_ in ("snap255", "snap300", "snap600", "snap1200", "snap3000") if have(t_, "ram.bin")}
    ok = all(ram[t_][0x21] == 2 for t_ in ("snap300", "snap600", "snap1200", "snap3000")) and ram["snap255"][0x21] == 0
    add("TitleState ($21) is 0 before the game starts and 2 on the idle title screen", ok, "%s" % [ram[t_][0x21] for t_ in ram])
    ok = ram["snap255"][0x4B] == 0 and 0 < ram["snap300"][0x4B] < 0x80 and all(ram[t_][0x4B] == 0x80 for t_ in ("snap600", "snap1200", "snap3000"))
    add("VblCount ($4B) counts frames from the game start and saturates at $80 (static: INC until bit 7 is set)", ok, "%s" % [ram[t_][0x4B] for t_ in ram])
    ok = all(ram[t_][0x20:0x100].count(0) >= 214 for t_ in ram) and ram["snap255"][0x20:0x100] == bytes(0xE0)
    add("zero page $20-$FF is all zero before the game starts and has only 10 non-zero bytes at the title screen", ok,
        "non-zero: %s" % [sum(1 for x in ram[t_][0x20:0x100] if x) for t_ in ram])

    # 2 executed code is static code (identical bytes)
    rows = parse_paths()
    game = [(a_, bb) for a_, bb in rows if 0x4000 <= a_ < 0xC000]
    bad = []
    for a_, bb in game:
        o = off(a_)
        i = BY_OFF.get(o)
        if i is None or ROM[o:o + len(bb)] != bb or i["len"] != len(bb):
            bad.append(a_)
    add("every executed cartridge instruction is a statically decoded instruction", not bad and len(game) > 0,
        "%d executed, %d mismatches %s" % (len(game), len(bad), [hex(x) for x in bad[:5]]))
    first = [r for r in rows if r[0] >= 0x8000 and r[0] < 0xC000]
    add("the first cartridge instruction executed is SEI at $8386", bool(first) and first[0] == (0x8386, b"\x78"), str(first[:1]))

    # 3 call trace
    if have("calls"):
        C = [l.split() for l in log("calls").splitlines() if l.startswith("C ")]
        roots = {off(x) for x in fj["roots"]}
        tails = {off(d) for _, d in fj["tail_calls"]}
        ent, bysite, other, bad = Counter(), Counter(), Counter(), []
        for _, e, r, fr in C:
            e, r = int(e, 16), int(r, 16)
            oe = off(e)
            ent[oe] += 1
            if oe not in FUNCS:
                bad.append((hex(e), "not a static function entry"))
            elif JSRS.get(off(r - 2)) == oe:
                bysite[(off(r - 2), oe)] += 1
            elif oe in roots or oe in tails:
                other[oe] += 1  # reset, interrupt handler, fall-through or tail-call entry
            else:
                bad.append((hex(e), hex(r - 2)))
        add("every observed function entry is a static entry reached by a static JSR, or is a root or tail-call target",
            not bad and len(C) > 0,
            "%d entries, %d distinct functions of %d, %d JSR sites seen, %d entries by interrupt/tail/fall-through, exceptions %s"
            % (len(C), len(ent), len(FUNCS), len(bysite), sum(other.values()), bad[:3]))
        frames = [int(c_[3]) for c_ in C]
        lo, hi = min(frames), max(frames)
        hs = Counter(int(c_[3]) for c_ in C if off(int(c_[1], 16)) == off(0x8B23))
        per = Counter(hs[k] for k in range(lo + 50, hi))
        add("UpdateHighScore runs exactly twice per frame, so one main-loop pass takes one frame", dict(per) == {2: hi - lo - 50},
            "calls per frame %s (frames %d-%d)" % (dict(per), lo + 50, hi))
        vb = sum(1 for c_ in C if off(int(c_[1], 16)) == off(0x85D1))
        add("the deferred vertical-blank handler runs once per frame", abs(vb - (hi - lo)) <= 2, "%d runs in %d frames" % (vb, hi - lo))

    # 4 hardware writes
    if have("hw"):
        H = [l.split() for l in log("hw").splitlines() if l.startswith("H ")]
        gamew = 0
        bad = []
        for _, ad, v, pc, fr in H:
            ad, pc = int(ad, 16), int(pc, 16)
            if 0x4000 <= pc < 0xC000:
                gamew += 1
                i = BY_OFF.get(off(pc))
                ok = i is not None and i["op"] in ("STA", "STX", "STY", "INC", "DEC", "ASL", "LSR", "ROL", "ROR")
                if ok:
                    base = i["arg"]
                    ok = base is not None and base <= ad <= base + 255
                if not ok:
                    bad.append((hex(pc), hex(ad)))
        add("every observed hardware write by the cartridge is made by a static store to that register", gamew > 0 and not bad,
            "%d writes by cartridge code, %d unexplained %s" % (gamew, len(bad), bad[:3]))

    # 5 chip state after start-up (frame 300) against the start-up code
    t = log("snap300")
    exp = {"DMACTL": "3E", "PMBASE": "20", "GRACTL": "03", "CONSOL": "04", "NMIEN": "C0", "SKCTL": "02", "IRQEN": "40"}
    got = {}
    for k in exp:
        m = re.search(r"^%s\s*[:=]\s*([0-9A-F]{2})" % k, t, re.M)
        got[k] = m.group(1) if m else None
    add("chip registers after start-up equal the values the start-up code stores", got == exp, str(got))
    m = re.search(r"VVBLKD\s+Vertical blank deferred\s+([0-9A-F]{4})", t)
    k = re.search(r"VKYBDF\s+Keyboard deferred\s+([0-9A-F]{4})", t)
    add("vectors VVBLKD and VKYBDF are the game's handlers $85D1 and $85E5",
        bool(m and k) and m.group(1) == "85D1" and k.group(1) == "85E5", "%s %s" % (m and m.group(1), k and k.group(1)))

    # 6 heat map: nothing written to the ROM windows; written RAM is inside RAM
    if have("heat"):
        wr_rom = [l for l in log("heat").splitlines() if re.match(r"\$[4-9AB][0-9A-F]{3}-", l) and "write" in l]
        add("no write to the cartridge ROM windows in 1200 frames", not wr_rom, "%d ranges written" % len(wr_rom))
    return R


def mutation_tests():
    """Each mutation damages one input of one property; the property must then fail."""
    global ROM, BY_OFF, JSRS, FUNCS
    out = []
    base = {n: ok for n, ok, _ in checks()}

    def failing(label):
        now = {n: ok for n, ok, _ in checks()}
        lost = [n for n in base if base[n] and not now.get(n, True)]
        out.append((label, bool(lost), lost[0][:60] if lost else "NOT DETECTED"))

    saved = (ROM, dict(BY_OFF), dict(JSRS), set(FUNCS))
    # 1 a different ROM byte inside executed start-up code (the LDX #5 operand at $838A)
    rom = bytearray(ROM)
    rom[0x238A] ^= 0x01
    ROM = bytes(rom)
    failing("ROM byte of an executed instruction changed")
    ROM, BY_OFF, JSRS, FUNCS = saved[0], dict(saved[1]), dict(saved[2]), set(saved[3])
    # 2 a static JSR site removed from the call map (JSR $8709 at the main loop)
    victim = next(k for k, v in JSRS.items() if v == off(0x8709))
    del JSRS[victim]
    failing("a static JSR site is missing from the call graph")
    JSRS = dict(saved[2])
    # 3 a static function entry missing
    FUNCS = set(saved[3]) - {off(0x8709)}
    failing("a static function entry is missing")
    FUNCS = set(saved[3])
    # 4 a static instruction missing
    del BY_OFF[off(0x8528)]
    failing("a static instruction is missing from the decode")
    BY_OFF = dict(saved[1])
    return out


def main(argv):
    if "--mutations" in argv:
        res = mutation_tests()
        for label, ok, why in res:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(r[1] for r in res) else 1
    R = checks()
    fail = 0
    for n, ok, t in R:
        print(("PASS " if ok else "FAIL ") + n + " :: " + t)
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
