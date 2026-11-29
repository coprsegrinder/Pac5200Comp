#!/usr/bin/env python3
"""Stage 50: constants and algorithm identification.

Part 1  constants: every immediate operand is classified by what the program does with it (stored to a hardware register, compared, used as a
        mask, added or subtracted, loaded as a count or offset, stored to a variable) and the recurring pairs (variable or array, constant) are listed.
Part 2  algorithms: the routines that implement a recognisable algorithm are described and each description is checked by running the ROM's own
        routine in the 6502 simulator against an independent model written in this file:
          AddScore $935C            decimal addition into the score line with leading-zero blanking and the bonus-life rule
          UpdateHighScore $8B23     digit-wise comparison and copy of a score into the high score
          SoundSequencerStep $73E3  one record of the sound table every fifth call
          UpdateGhostTargets $9A06  target position of one ghost per two passes (four behaviours)
          JunctionDirections $93CF  direction mask of the maze junction grid
Part 3  idioms and timing: the arithmetic idioms the program uses and the actions that run on a fraction of the passes (PassCounter masks).

Usage: python -I tools/algorithms.py [rom]            report
       python -I tools/algorithms.py [rom] --check    verify the models against the ROM routines (exit 1 on any failure)
"""
import os
import random
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import calling as C  # noqa: E402
import sim6502 as S  # noqa: E402

IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)
PASS, PLAYER, LIVES, BONUS, ADDV = 0xDE, 0x33, 0x34, 0x36, 0x72
ACTY, ACTX, ACTDIR, MODE, TGTX, TGTY = 0x63, 0x68, 0x6D, 0xAC, 0xA0, 0xA4
SCORE = {0: 0x202A, 1: 0x2047}
HIGH = 0x2039
ROMB = 0x6000


def rb(rom, a):
    return rom[a - ROMB]


def run(rom, entry, ram, regs=None, hw=0, steps=30000):
    return S.run(rom, entry, regs or {"A": 0, "X": 0, "Y": 0}, {}, ram, hw_value=hw, max_steps=steps)


def blank_ram():
    return {a: 0 for a in range(0x400)}


# ------------------------------------------------------------------------------------------------ score models
def enc(v, blank_lead=True):
    """Screen codes of a 6-digit number: digit d is code $10 + d, leading zeros are blank (code 0), the last digit is always shown."""
    ds = [(v // 10 ** (5 - i)) % 10 for i in range(6)]
    out, lead = [], True
    for i, d in enumerate(ds):
        if lead and d == 0 and i < 5 and blank_lead:
            out.append(0)
        else:
            lead = False
            out.append(0x10 + d)
    return out


def dec(codes):
    v = 0
    for c in codes:
        v = v * 10 + (0 if c == 0 else c - 0x10)
    return v


def put(ram, base, codes):
    for i, c in enumerate(codes):
        ram[base + i] = c


def get(res, ram, base, n=6):
    return [res.writes.get(base + i, ram.get(base + i, 0)) for i in range(n)]


def test_add_score(rom, trials=400, seed=5):
    """Model: new = (old + add) mod 10^6 as numbers (blank = 0); the add vector at $72-$77 is cleared; the extra life rule."""
    rng = random.Random(seed)
    bad, lives_ok = 0, 0
    for t in range(trials):
        p = t % 2
        v = rng.choice([0, rng.randrange(0, 1000000), rng.randrange(0, 20000), rng.randrange(9000, 10100)])
        a = rng.choice([10, 50, 100, 200, 500, 1000, rng.randrange(0, 1000000)])
        ram = blank_ram()
        ram[PLAYER] = p
        put(ram, SCORE[p], enc(v))
        for i, d in enumerate([(a // 10 ** (5 - i)) % 10 for i in range(6)]):
            ram[ADDV + i] = d
        ram[BONUS + p] = rng.choice([0, 0, 1])
        ram[LIVES + p] = rng.randrange(1, 4)
        res = run(rom, 0x935C, ram)
        out = get(res, ram, SCORE[p])
        if not res.ok or dec(out) != (v + a) % 1000000 or any(res.writes.get(ADDV + i, ram[ADDV + i]) != 0 for i in range(6)):
            bad += 1
        # extra life: awarded when the ten-thousands digit (second position) is shown and the flag is 0
        lives_before, lives_after = ram[LIVES + p], res.writes.get(LIVES + p, ram[LIVES + p])
        want = (out[1] != 0 and ram[BONUS + p] == 0)
        if (lives_after == lives_before + 1) == want and (res.writes.get(BONUS + p, ram[BONUS + p]) == 1 or not want):
            lives_ok += 1
    return trials, bad, lives_ok


def test_bonus_sequence(rom):
    """Add 100 points repeatedly from 0 (displayed state carried from call to call): exactly one extra life, when the score first shows a
    ten-thousands digit (displayed value >= 10000)."""
    p = 0
    ram = blank_ram()
    ram[PLAYER] = p
    put(ram, SCORE[p], enc(0))
    ram[LIVES] = 3
    awards = []
    for step in range(220):
        for i, d in enumerate([0, 0, 0, 1, 0, 0]):
            ram[ADDV + i] = d
        res = run(rom, 0x935C, ram)
        for a, v in res.writes.items():
            ram[a] = v
        if res.writes.get(LIVES, 3) != 3 and not awards:
            awards.append((step, dec(get(res, ram, SCORE[p]))))
        if len(awards) and ram[LIVES] > 4:
            break
    return awards, ram[LIVES], dec(get(res, ram, SCORE[p]))


def test_high_score(rom, trials=300, seed=6):
    rng = random.Random(seed)
    bad = 0
    for t in range(trials):
        x = 0x2A if t % 2 == 0 else 0x47
        pv, hv = rng.randrange(0, 1000000), rng.randrange(0, 1000000)
        if t % 5 == 0:
            hv = pv
        elif t % 5 == 1:
            hv = pv + rng.choice([-1, 1, -10, 10]) if 0 <= pv + 1 < 999990 else pv      # differ only in the last digits
            hv = max(0, hv)
        ram = blank_ram()
        put(ram, 0x2000 + x, enc(pv))
        put(ram, HIGH, enc(hv))
        res = run(rom, 0x8B23, ram, regs={"A": 0, "X": x - 0x00, "Y": 0})
        out = get(res, ram, HIGH)
        # digit codes order like the numbers (blank = 0 < $10 < ... < $19), so the digit-wise comparison equals the numeric comparison
        if not res.ok or dec(out) != max(pv, hv) or get(res, ram, 0x2000 + x) != enc(pv):
            bad += 1
    return trials, bad


# ------------------------------------------------------------------------------------------------ sound sequencer
def test_sound(rom, calls=80):
    ram = blank_ram()
    ram[PASS] = 0
    ram[0x231E] = 0
    log = []
    for k in range(calls):
        idx = ram.get(0x231E, 0)
        res = run(rom, 0x73E3, ram)
        for a, v in res.writes.items():
            ram[a] = v
        log.append((idx, [(a, v) for a, v in res.hw_writes]))
    plays = [(k, idx, hw) for k, (idx, hw) in enumerate(log) if hw]
    ok = bool(plays)
    for k, idx, hw in plays:
        rec = [rb(rom, 0x7EE0 + 4 * idx + j) for j in range(4)]
        ok &= [(0xE800 + j, rec[j]) for j in range(4)] == hw or [v for a, v in hw] == rec
    gaps = {plays[j + 1][0] - plays[j][0] for j in range(len(plays) - 1)}
    return ok, len(plays), gaps, [idx for _, idx, _ in plays][:6]


# ------------------------------------------------------------------------------------------------ ghost targets
def ghost_model(rom, g, mode, e7, pac, ghost, d71, rnd):
    """Expected (target x, target y) of ghost g, or None for 'unchanged'."""
    pacx, pacy = pac
    if mode == 0x82:
        return pacx, pacy
    if mode != 0x02:
        return None
    if e7 == 0:
        return rb(rom, 0x9D19 + 2 * g), rb(rom, 0x9D19 + 2 * g + 1)
    if g == 0:
        return pacx, pacy
    gx, gy = ghost
    if g == 1:
        if d71 & 1:
            return pacx, (pacy - 0x18) & 0xFF
        if d71 & 2:
            return pacx, (pacy + 0x18) & 0xFF
        if d71 & 4:
            return (pacx - 0x18) & 0xFF, pacy
        if d71 & 8:
            return (pacx + 0x18) & 0xFF, pacy
        return None
    if g == 2:
        def axis(p, q, hi, lo):
            c1 = 1 if p >= q else 0
            t = (p - q) & 0xFF
            s = t + p + c1
            if s > 0xFF:
                return hi if p >= q else lo
            return s
        return axis(pacx, gx, 0xBE, 0x2A), axis(pacy, gy, 0xC0, 0x3C)
    if g == 3:
        if abs(gy - pacy) >= 0x50 or abs(gx - pacx) >= 0x50:
            return pacx, pacy
        return rnd, rb(rom, 0x8386 + rnd)
    return None


def test_ghosts(rom, trials=600, seed=7):
    rng = random.Random(seed)
    bad, seen = 0, Counter()
    for t in range(trials):
        g = t % 4
        mode = rng.choice([0x82, 0x02, 0x02, 0x02, 0x00])
        e7 = rng.choice([0, 1, 1])
        pac = (rng.randrange(0x30, 0xC0), rng.randrange(0x30, 0xC0))
        ghost = (rng.randrange(0x30, 0xC0), rng.randrange(0x30, 0xC0)) if rng.random() < 0.5 else (pac[0] + rng.randrange(-0x30, 0x30), pac[1] + rng.randrange(-0x30, 0x30))
        ghost = (ghost[0] & 0xFF, ghost[1] & 0xFF)
        d71 = rng.choice([1, 2, 4, 8, 0])
        rnd = rng.randrange(256)
        ram = blank_ram()
        ram[PASS] = 2 * g + 8 * rng.randrange(4)
        ram[MODE + g] = mode
        ram[0xE7] = e7
        ram[ACTX + 4], ram[ACTY + 4] = pac
        ram[ACTX + g], ram[ACTY + g] = ghost
        ram[ACTDIR + 4] = d71
        for i in range(4):
            ram[TGTX + i], ram[TGTY + i] = 0x11 + i, 0x22 + i
        res = run(rom, 0x9A06, ram, hw=rnd)
        want = ghost_model(rom, g, mode, e7, pac, ghost, d71, rnd)
        # ghost 1 keeps its Y in the same element: target arrays are $A0[g] (x) and $A4[g] (y)
        got = (res.writes.get(TGTX + g, ram[TGTX + g]), res.writes.get(TGTY + g, ram[TGTY + g]))
        exp = (ram[TGTX + g], ram[TGTY + g]) if want is None else want
        seen[(g, mode, e7 != 0)] += 1
        if not res.ok or got != exp:
            bad += 1
    # the routine runs only on even passes: an odd pass changes nothing
    ram = blank_ram()
    ram[PASS] = 3
    ram[MODE] = 0x82
    ram[ACTX + 4], ram[ACTY + 4] = 0x70, 0x80
    res = run(rom, 0x9A06, ram)
    odd_ok = res.ok and not any(a in res.writes and res.writes[a] != ram.get(a, 0) for a in range(0xA0, 0xA8))
    return trials, bad, odd_ok, len(seen)


# ------------------------------------------------------------------------------------------------ junction lookup
def test_junction(rom):
    ys = [rb(rom, 0x9BC6 + i) for i in range(10)]
    xs = [rb(rom, 0x9BD0 + i) for i in range(10)]
    grid = [rb(rom, 0x9416 + i) for i in range(154)] + [0] * 6
    bad, n = 0, 0
    for obj in (0, 2, 4):
        for amode in (0, 2):
            for r in range(10):
                for c in range(10):
                    ram = blank_ram()
                    ram[ACTY + obj], ram[ACTX + obj] = ys[r], xs[c]
                    ram[MODE + obj] = amode
                    raw = grid[r * 16 + c]
                    if raw < 0x80:
                        want = raw
                    else:
                        want = raw & 0x0F
                        if obj != 4 and amode == 2:
                            want &= 0x0E
                    res = run(rom, 0x93CF, ram, regs={"A": 0, "X": obj, "Y": 0})
                    n += 1
                    if not res.ok or res.regs["A"] != want:
                        bad += 1
    ram = blank_ram()
    ram[ACTY], ram[ACTX] = 0x10, 0x10
    off = run(rom, 0x93CF, ram, regs={"A": 0, "X": 0, "Y": 0})
    return n, bad, off.regs["A"] == 0


# ------------------------------------------------------------------------------------------------ constants and idioms
def constants(ins):
    roles = defaultdict(Counter)
    pairs = Counter()
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            if i["mode"] != IMM:
                continue
            v = i["arg"]
            op = i["op"]
            nxt = body[k + 1] if k + 1 < len(body) and body[k + 1]["addr"] == i["addr"] + i["len"] else None
            prv = body[k - 1] if k and body[k - 1]["addr"] + body[k - 1]["len"] == i["addr"] else None
            if op in ("LDA", "LDX", "LDY"):
                reg = op[2]
                dest = nxt and nxt["op"] in ("STA", "STX", "STY") and nxt["op"][2] == reg and nxt["mode"] in (ZP, ABS, ZPX, ABX, ABY)
                if dest and nxt["arg"] >= 0xC000:
                    roles["hardware"][v] += 1
                elif dest and nxt["arg"] < 0x4000:
                    roles["variable"][v] += 1
                    pairs[(A.ram_name(nxt["arg"]) or "$%04X" % nxt["arg"], v)] += 1
                elif op in ("LDX", "LDY"):
                    roles["count/offset"][v] += 1
                else:
                    roles["register"][v] += 1
            elif op in ("CMP", "CPX", "CPY"):
                roles["compare"][v] += 1
                if prv and prv["op"] in ("LDA", "LDX", "LDY") and prv["mode"] in (ZP, ABS, ZPX, ABX) and prv["arg"] < 0x4000:
                    pairs[("compare " + (A.ram_name(prv["arg"]) or "$%04X" % prv["arg"]), v)] += 1
            elif op in ("AND", "ORA", "EOR"):
                roles["mask"][v] += 1
            elif op in ("ADC", "SBC"):
                roles["step"][v] += 1
    return roles, pairs


def idioms(ins):
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    c = Counter()
    where = defaultdict(set)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        ops = [i["op"] for i in body]
        for k in range(len(body)):
            if ops[k:k + 5] == ["SEC", "SBC", "BCS", "EOR", "ADC"] or ops[k:k + 4] == ["SBC", "BCS", "EOR", "ADC"]:
                c["absolute difference |a - b| (SBC, BCS, EOR #$FF, ADC #1)"] += 1
                where["absolute difference |a - b| (SBC, BCS, EOR #$FF, ADC #1)"].add(f)
            if ops[k:k + 4] == ["ASL", "ASL", "ASL", "ASL"] and body[k]["mode"] == ACC:
                c["multiply by 16 (four ASL A)"] += 1
                where["multiply by 16 (four ASL A)"].add(f)
            if ops[k:k + 2] in (["ASL", "ASL"],) and body[k]["mode"] == ACC and ops[k:k + 3] != ["ASL", "ASL", "ASL"]:
                c["multiply by 4 (two ASL A)"] += 1
                where["multiply by 4 (two ASL A)"].add(f)
            if ops[k:k + 3] in (["TAY", "LDA", "STA"], ["TAX", "LDA", "STA"]) and body[k + 1]["mode"] in (ABX, ABY):
                c["table lookup (TAX/TAY then LDA table,idx)"] += 1
                where["table lookup (TAX/TAY then LDA table,idx)"].add(f)
            if ops[k:k + 3] == ["CMP", "BCC", "LDA"] and body[k]["mode"] == IMM and body[k + 2]["mode"] == IMM:
                c["clamp (CMP #k, BCC, LDA #m)"] += 1
                where["clamp (CMP #k, BCC, LDA #m)"].add(f)
            if ops[k:k + 3] == ["LDA", "EOR", "STA"] and body[k + 1]["mode"] == IMM:
                c["toggle a flag (EOR #mask)"] += 1
                where["toggle a flag (EOR #mask)"].add(f)
            if ops[k:k + 2] == ["SED", "CLC"] or ops[k] == "SED":
                c["decimal mode (SED)"] += 1
                where["decimal mode (SED)"].add(f)
            if ops[k:k + 3] == ["EOR", "ADC", "BCC"] or ops[k:k + 2] == ["EOR", "ADC"]:
                c["two's complement negate (EOR #$FF, ADC #1)"] += 1
                where["two's complement negate (EOR #$FF, ADC #1)"].add(f)
    return c, where


def periodic(ins):
    """Actions that run on a fraction of the main-loop passes: LDA PassCounter / AND #m / BNE|BEQ."""
    out = []
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            if i["op"] == "LDA" and i["mode"] == ZP and i["arg"] == PASS and k + 2 < len(body):
                n = body[k + 1]
                if n["op"] == "AND" and n["mode"] == IMM:
                    out.append((f, i["addr"], n["arg"], body[k + 2]["op"]))
                elif n["op"] == "CMP" and n["mode"] == IMM:
                    out.append((f, i["addr"], -n["arg"], body[k + 2]["op"]))
    return out


def report(rom):
    fj, cfg, ins, *_ = C.analyse(rom)
    print("== Stage 50: constants ==")
    roles, pairs = constants(ins)
    tot = sum(sum(c.values()) for c in roles.values())
    print("immediate operands: %d; by role: %s" % (tot, {k: sum(c.values()) for k, c in sorted(roles.items(), key=lambda kv: -sum(kv[1].values()))}))
    for k in ("hardware", "variable", "compare", "mask", "step", "count/offset"):
        print("  most used %s constants: %s" % (k, ", ".join("$%02X x%d" % kv for kv in roles[k].most_common(8))))
    print("  recurring (variable or array, constant) pairs: %s" % ", ".join("%s=$%02X x%d" % (a, v, n) for (a, v), n in pairs.most_common(14) if n >= 3))
    print("\n== Stage 50: algorithms (each model run against the ROM routine) ==")
    n, bad, lok = test_add_score(rom)
    print("AddScore $935C: %d random additions, %d mismatches with (old + add) mod 10^6; extra-life rule agrees in %d" % (n, bad, lok))
    aw, lives, last = test_bonus_sequence(rom)
    print("  bonus sequence: adding 100 points per call: extra life at call %s (score shown %s); lives afterwards %d" % (aw[0][0] if aw else None, aw[0][1] if aw else None, lives))
    n, bad = test_high_score(rom)
    print("UpdateHighScore $8B23: %d cases, %d mismatches with max(player, high)" % (n, bad))
    ok, plays, gaps, idxs = test_sound(rom)
    print("SoundSequencerStep $73E3: record written to the audio registers matches SoundRecords: %s; %d records in 80 calls, call gaps %s, indexes %s" % (ok, plays, sorted(gaps), idxs))
    n, bad, odd, kinds = test_ghosts(rom)
    print("UpdateGhostTargets $9A06: %d cases (%d behaviours), %d mismatches; odd passes change nothing: %s" % (n, kinds, bad, odd))
    n, bad, off = test_junction(rom)
    print("JunctionDirections $93CF: %d grid cells x objects/modes, %d mismatches; a position off the grid returns 0: %s" % (n, bad, off))
    print("\n== Stage 50: idioms and timing ==")
    c, where = idioms(ins)
    for k, v in c.most_common():
        print("  %-60s %3d  in %d functions" % (k, v, len(where[k])))
    print("  actions on a fraction of the passes (function, mask or compare):")
    for f, a, m, br in sorted(periodic(ins)):
        print("    $%04X at $%04X: %s" % (f, a, ("AND #$%02X: every %d passes" % (m, m + 1)) if m > 0 else "CMP #$%02X" % -m))
    print("  random numbers: %d reads of RANDOM, in %s" % (sum(1 for i in ins if i["mode"] == ABS and i["arg"] == 0xE80A), " ".join("$%04X" % f for f in sorted({i["func"] for i in ins if i["mode"] == ABS and i["arg"] == 0xE80A}))))


def mutate(rom, off, val):
    b = bytearray(rom)
    b[off] = val
    return bytes(b)


def check(rom):
    results = []
    n, bad, lok = test_add_score(rom)
    results.append(("AddScore $935C equals (old + add) mod 10^6 in %d random cases" % n, bad == 0))
    results.append(("the extra-life rule (second score digit shown and flag clear: lives + 1, flag set) holds in all cases (%d)" % lok, lok == n))
    aw, lives, last = test_bonus_sequence(rom)
    results.append(("adding 100 points per call gives exactly one extra life, when the score first reaches 10,000 (at %s)" % (aw[0][1] if aw else None), len(aw) == 1 and aw[0][1] == 10000 and lives == 4))
    n, bad = test_high_score(rom)
    results.append(("UpdateHighScore $8B23 leaves max(player score, high score) in the high-score field (%d cases)" % n, bad == 0))
    ok, plays, gaps, idxs = test_sound(rom)
    results.append(("SoundSequencerStep $73E3 plays the next SoundRecords entry every 5th call (gaps %s, records %s)" % (sorted(gaps), idxs), ok and gaps == {5} and idxs == list(range(len(idxs)))))
    n, bad, odd, kinds = test_ghosts(rom)
    results.append(("UpdateGhostTargets $9A06 reproduces the four target behaviours and the home corners (%d cases, %d behaviours)" % (n, kinds), bad == 0 and odd and kinds >= 12))
    n, bad, off = test_junction(rom)
    results.append(("JunctionDirections $93CF returns the table mask with the ghost restrictions for every grid cell (%d cases)" % n, bad == 0 and off))
    # mutation tests: break one constant in each routine, the model must disagree
    mm = {
        "AddScore: ORA #$10 changed to ORA #$20 ($9382)": (0x9383 - ROMB, 0x20, test_add_score, lambda r: r[1] > 0),
        "UpdateHighScore: CPY #$06 changed to #$05 ($8B33)": (0x8B34 - ROMB, 0x05, test_high_score, lambda r: r[1] > 0),
        "SoundSequencerStep: CMP #$04 changed to #$03 ($73E5)": (0x73E6 - ROMB, 0x03, test_sound, lambda r: not (r[0] and r[2] == {5})),
        "UpdateGhostTargets: ghost 1 offset #$18 changed to #$10 ($9A91)": (0x9A92 - ROMB, 0x10, test_ghosts, lambda r: r[1] > 0),
        "JunctionDirections: AND #$0E changed to #$0A ($940F)": (0x9410 - ROMB, 0x0A, test_junction, lambda r: r[1] > 0),
    }
    for name, (off, val, fn, bad_) in mm.items():
        m = mutate(rom, off, val)
        try:
            r = fn(m)
            det = bad_(r)
        except Exception:
            det = True
        results.append(("mutation detected: " + name, det))
    bad = [n_ for n_, ok_ in results if not ok_]
    for n_, ok_ in results:
        print("%-4s %s" % ("PASS" if ok_ else "FAIL", n_))
    print("RESULT:", "all invariants hold" if not bad else "%d INVARIANTS FAILED" % len(bad))
    return 0 if not bad else 1


def main(argv):
    path, mode = "Pac-Man.a52", "report"
    for a in argv:
        if a == "--check":
            mode = "check"
        else:
            path = a
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    if mode == "check":
        return check(rom)
    report(rom)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
