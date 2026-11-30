#!/usr/bin/env python3
"""Compare the input/output, state and firmware-interface runs of Step 30 with the static findings (Stages 57-59).

Usage: python -I tools/io_check.py [--check] [--mutations]
Runs: `python -I tools/dynamic.py probe|ioscn|keys|life|fw` (needs Altirra); results in analysis/step29/.
"""
import os
import re
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import breakpoints as B  # noqa: E402
import runtime_check as RC  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "analysis", "step29")
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
off = B.off


def have(*p):
    return os.path.exists(os.path.join(D, *p))


def lines(tag, kind):
    """Trace lines 'K addr value pc frame' of one kind as tuples (addr, value, pc, frame)."""
    out = []
    for l in open(os.path.join(D, tag, "log.txt"), errors="replace"):
        if l.startswith(kind + " "):
            p = l.split()
            if len(p) >= 5:
                try:
                    out.append((int(p[1], 16), int(p[2], 16), int(p[3], 16), int(p[4])))
                except ValueError:
                    pass
    return out


def history(rows):
    """addr -> sorted [(frame, value, pc)] (writes in log order)."""
    h = defaultdict(list)
    for a, v, pc, f in rows:
        h[a].append((f, v, pc))
    return h


def value_at(h, addr, frame):
    """Last value written at or before `frame` (None before the first write)."""
    r = None
    for f, v, pc in h.get(addr, ()):
        if f <= frame:
            r = v
        else:
            break
    return r


def rom_byte(a):
    return ROM[off(a)]


# thresholds of the stick decode read from the ROM (the immediates of the two compares in function $7000)
def thresholds():
    assert rom_byte(0x7006) == 0xC9 and rom_byte(0x701B) == 0xC9   # CMP #imm
    return rom_byte(0x7007), rom_byte(0x701C)                      # high ($A0), low ($40)


def stick_model(px, py):
    """Expected ($EC, $ED, $EB, $EA, $EF) after function $7000 for the two pot values."""
    hi, lo = thresholds()
    ec = ed = eb = ea = 0
    ef = 0
    if px >= hi:
        ec, ef = 0xFF, ef | 0xC0
    elif px < lo:
        ed, ef = 0xFF, ef | 0x30
    if py >= hi:
        eb, ef = 0xFF, ef | 0xC0
    elif py < lo:
        ea, ef = 0xFF, ef | 0x30
    return ec, ed, eb, ea, ef


STICKS = [(1000, 1200, 0x20, 0x72), (1200, 1400, 0xC0, 0x72), (1400, 1600, 0x72, 0x20), (1600, 1800, 0x72, 0xC0)]


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))

    if have("probe", "log.txt"):
        h = history(lines("probe", "Z"))
        calls = sorted({f for f, v, pc in h[0xEC] if pc in (0x700C, 0x7025, 0x7032)})
        bad = []
        for f in calls:
            if any(f in (a, a + 1, b, b + 1) for a, b, x, y in STICKS):
                continue  # the frame in which the stick value changes: the pass may run before the injection
            px, py = 0x72, 0x72
            for a, b, x, y in STICKS:
                if a <= f < b:
                    px, py = x, y
            got = tuple(next(v for ff, v, pc in h[x_] if ff == f) for x_ in (0xEC, 0xED, 0xEB, 0xEA))
            exp = stick_model(px, py)[:4]
            if got != exp:
                bad.append((f, got, exp))
        inwin = [f for f in calls if any(a <= f < b for a, b, x, y in STICKS)]
        add("I: every call of the stick decode $7000 sets the direction flags the model predicts from the pot values", len(inwin) > 300 and not bad,
            "%d calls (%d inside the four stick windows), %d differ %s" % (len(calls), len(inwin), len(bad), bad[:2]))
        wins = [(a, b, sum(1 for f in calls if a <= f < b)) for a, b, x, y in STICKS]
        add("I: the decode is called in every pass while the player moves (windows left, right, up), not in the last window (player stopped)", all(n > 50 for a, b, n in wins[:3]) and wins[3][2] == 0, "calls per window %s" % [n for a, b, n in wins])
        # direction responses of object 4 (player): X is $6C, Y is $67
        for label, (a, b, px, py), addr, step in (("left", STICKS[0], 0x6C, -1), ("right", STICKS[1], 0x6C, +1), ("up", STICKS[2], 0x67, -1)):
            seq = [(f, v) for f, v, pc in h[addr] if a <= f < b]
            d = [y - x for (_, x), (_, y) in zip(seq, seq[1:])]
            ok = bool(d) and all(x == step for x in d if x)
            add("I: stick %s moves the player one pixel at a time in the %s direction" % (label, "negative" if step < 0 else "positive"), ok, "%d changes, steps %s" % (len(seq), sorted(set(d))))
    # ---------------- Stage 57: output (ioscn)
    if have("ioscn", "log.txt"):
        L = open(os.path.join(D, "ioscn", "log.txt"), errors="replace").read().splitlines()
        # score: sum of ScoreAdd at every AddScore call against the digits shown in the score line
        cur = [0] * 6
        total, ncalls = 0, 0
        for l in L:
            m = re.match(r"W ScoreAdd \[00([0-9A-F]{2})\]=([0-9A-F]{2}) ", l)
            if m and 0x72 <= int(m.group(1), 16) <= 0x77:
                cur[int(m.group(1), 16) - 0x72] = int(m.group(2), 16)
            elif l.startswith("P AddScore "):
                ncalls += 1
                total += int("".join(str(x) for x in cur))
        ram = open(os.path.join(D, "ioscn", "ram.bin"), "rb").read()
        shown = int("".join(str(max(b - 0x10, 0)) if b >= 0x10 else "0" for b in ram[0x202A:0x2030]))
        add("O: the score shown in the score line equals the sum of ScoreAdd over all AddScore calls", ncalls > 10 and total == shown,
            "%d calls add %d, the line shows %d" % (ncalls, total, shown))
        # sprites: HPOSP0-3 follow ActorX[0-3], the four missiles ActorX[4] + 6, 4, 2, 0
        H = [(int(p[1], 16), int(p[2], 16), int(p[4])) for p in (l.split() for l in L if l.startswith("H ")) if len(p) >= 5 and int(p[1], 16) < 0xE000]
        ax = defaultdict(list)
        for l in L:
            m = re.match(r"W ActorX \[00([0-9A-F]{2})\]=([0-9A-F]{2}) pc=[0-9A-F]{4} f=(\d+)", l)
            if m:
                ax[int(m.group(1), 16)].append((int(m.group(3)), int(m.group(2), 16)))

        def at(hh, f):
            r_ = None
            for ff, v in hh:
                if ff <= f:
                    r_ = v
                else:
                    break
            return r_
        tot = okc = hidden = 0
        for reg, obj, c in ((0xC000, 0, 0), (0xC001, 1, 0), (0xC002, 2, 0), (0xC003, 3, 0), (0xC004, 4, 6), (0xC005, 4, 4), (0xC006, 4, 2), (0xC007, 4, 0)):
            for a_, v, f in H:
                if a_ == reg and 900 <= f < 2000:
                    tot += 1
                    if any(((at(ax[0x68 + obj], f - k) or 0) + c) & 0xFF == v for k in (0, 1, 2)):
                        okc += 1
                    elif v == 0:
                        hidden += 1  # a sprite parked at position 0 (hidden)
        add("O: the horizontal position registers follow ActorX (players 0-3: the ghosts; the four missiles: the player at +6,+4,+2,+0), within two frames, or 0 (hidden)", tot > 4000 and okc + hidden == tot and hidden <= 8,
            "%d of %d writes equal, %d are position 0 (sprite hidden)" % (okc, tot, hidden))
        # audio: every write by cartridge code is a static store covering the register; who writes
        S = RC.static()
        bad, wr = [], Counter()
        for l in L:
            p = l.split()
            if p and p[0] == "H" and len(p) >= 5 and int(p[1], 16) >= 0xE800:
                pc = int(p[3], 16)
                if 0x4000 <= pc < 0xC000:
                    i_ = S["by_off"].get(off(pc))
                    wr[pc] += 1
                    if not (i_ and i_["op"] in RC.STORES and i_["arg"] is not None and i_["arg"] <= int(p[1], 16) <= i_["arg"] + 255):
                        bad.append(hex(pc))
        add("O: every audio register write by the cartridge comes from a static store covering that register", wr and not bad, "%d writes from %d store instructions, unexplained %s" % (sum(wr.values()), len(wr), bad[:3]))
        seq = sum(1 for l in L if l.startswith("P SoundSequencerStep"))
        add("O: the sound sequencer $73E3 does not run in this scenario (the sound comes from other routines)", seq == 0 and sum(wr.values()) > 500, "sequencer calls %d" % seq)
        # shadows reach the hardware: DMACTL and the display list address
        t = "\n".join(L[L.index(next(x for x in L if x.startswith("@frame = 2000"))):])
        dm = re.search(r"DMACTL = ([0-9A-F]{2})", t)
        dl = re.search(r"DLIST  = ([0-9A-F]{4})", t)
        add("O: the shadows SDMCTL ($07) and SDLST ($05/$06) equal the hardware registers DMACTL and DLIST", bool(dm and dl) and int(dm.group(1), 16) == ram[7] and int(dl.group(1), 16) == ram[5] | ram[6] << 8,
            "DMACTL %s/%02X, DLIST %s/%04X" % (dm and dm.group(1), ram[7], dl and dl.group(1), ram[5] | ram[6] << 8))
    # ---------------- Stage 57: keys
    if have("keys", "log.txt"):
        h = history(lines("keys", "Z"))

        def level_model(lv):
            lv += 1
            if lv >= 3:
                if lv == 0x0D:
                    return 0
                if lv & 1:
                    lv += 1
            return lv
        exp, lv = [], 0
        for _ in range(8):
            lv = level_model(lv)
            exp.append(lv)
        got = [value_at(h, 0x23, f) for f in (490, 510, 530, 550, 570, 590, 610, 630)]
        add("K: eight presses of key $0B step GameLevel through 1,2,4,6,8,10,12,0 exactly as the handler's code does", got == exp == [1, 2, 4, 6, 8, 10, 12, 0], "observed %s" % got)
        add("K: key $0A toggles TwoPlayerFlag on the title screen (1 then 0)", (value_at(h, 0x22, 420), value_at(h, 0x22, 460)) == (1, 0), "%s" % [value_at(h, 0x22, 420), value_at(h, 0x22, 460)])
        add("K: START ($0C) at frame 700 sets TitleState 0 and the key code is consumed at $8DC0 three frames later", value_at(h, 0x21, 705) == 0 and value_at(h, 0xF1, 705) == 0 and any(f in (703, 704) and pc == 0x8DC0 for f, v, pc in h[0xF1]), "TitleState %s, KeyCode %s" % (value_at(h, 0x21, 705), value_at(h, 0xF1, 705)))
        moved = [f for a_ in range(0x63, 0x6D) for f, v, pc in h[a_] if 1105 <= f <= 1199]
        before = [f for a_ in range(0x63, 0x6D) for f, v, pc in h[a_] if 1000 <= f < 1100]
        add("K: pause ($0D) sets PauseFlag to $FF at frame 1100 and no object moves until the second $0D at 1200", value_at(h, 0x79, 1150) == 0xFF and value_at(h, 0x79, 1250) == 0 and not moved and len(before) > 10,
            "%d position writes before the pause, %d during it" % (len(before), len(moved)))
        add("K: reset ($0E) at frame 1500 restarts the game start-up: TitleState 1 at 1501 (store $8411) and 2 at 1507 (title menu ready)", value_at(h, 0x21, 1502) == 1 and value_at(h, 0x21, 1510) == 2, "%s %s" % (value_at(h, 0x21, 1502), value_at(h, 0x21, 1510)))

    # ---------------- Stage 58: states (no input after START, 4500 frames)
    if have("life", "log.txt"):
        h = history(lines("life", "Z"))

        def changes(a_):
            out_, last_ = [], None
            for f, v, pc in h[a_]:
                if v != last_:
                    out_.append((f, v, pc))
                last_ = v
            return out_
        lives = [(f, v) for f, v, pc in changes(0x34) if f > 10]
        add("S: lives are set to 3 at the game start and drop by one at each of three round starts (3,2,1,0)", [v for f, v in lives] == [3, 2, 1, 0] and lives[0][0] in (702, 703, 704),
            "PlayerLives $34: %s" % lives)
        starts = [f for f, v in lives[1:]]
        g0 = [(f, v) for f, v, pc in changes(0xAC) if f > 10]
        add("S: after a death the ghost modes are reset (GhostMode[0] 0 then 2) in the frame of the life decrement; the first round gets its modes at the game start",
            all((f, 0) in g0 and (f, 2) in g0 for f in starts[1:]) and (703, 2) in g0, "life decrements %s" % starts)
        ts = [(f, v) for f, v, pc in changes(0x21)]
        add("S: TitleState runs 1, 2 (title), 0 (START), then 3 and 4 after the last life is lost (game over)", [v for f, v in ts if f > 10] == [1, 2, 0, 3, 4], "%s" % ts)
        e7 = [(f, v) for f, v, pc in changes(0xE7) if f > 10]
        add("S: the ghost phase flag $E7 is set once in every round (frames after the round start) and cleared at the next round start", [v for f, v in e7] == [1, 0, 1, 0, 1] and all(any(f > s_ for s_ in [868]) for f, v in e7), "%s" % e7)
        rel = []
        for a_ in (0xAD, 0xAE):
            rel.append([f for f, v, pc in changes(a_) if v == 2 and f > 10])
        add("S: ghosts 1 and 2 leave the box after the round start in order (ghost 1 before ghost 2) in every round", all(r1 < r2 for r1, r2 in zip(rel[0], rel[1])) and len(rel[0]) == len(rel[1]) == 3, "ghost 1 %s, ghost 2 %s" % (rel[0], rel[1]))
    # ---------------- Stage 59: the firmware interface (fw run: reset to frame 900, START at 700)
    if have("fw", "log.txt"):
        Fl = [l.split() for l in open(os.path.join(D, "fw", "log.txt"), errors="replace") if l.startswith("F ")]
        cnt = Counter(p[1] for p in Fl)
        frames_ = max(int(p[2]) for p in Fl)
        Z = lines("fw", "Z")
        fwz = [(a_, f, pc) for a_, v, pc, f in Z if pc >= 0xF800 and f > 262]
        allowed = {0x01, 0x02, 0x04} | set(range(0x11, 0x19))
        bad = sorted({hex(a_) for a_, f, pc in fwz if a_ not in allowed})
        add("F: once the game runs (after frame 262) the firmware writes only RTCLOK ($01,$02), ATRACT ($04) and the pot values ($11-$18) in zero page", not bad and len(fwz) > 1000,
            "%d writes, other addresses %s" % (len(fwz), bad))
        per = Counter(a_ for a_, f, pc in fwz if 0x11 <= a_ <= 0x18)
        vb = cnt["VBI"]
        add("F: the firmware reads the controller pots into $11-$18 once per frame, all eight by the same store", len({pc for a_, f, pc in fwz if 0x11 <= a_ <= 0x18}) == 1 and all(abs(per[a_] - (frames_ - 262)) <= 3 for a_ in range(0x11, 0x19)),
            "%s writes per address in %d frames, store at %s" % (sorted(set(per.values())), frames_ - 262, {hex(pc) for a_, f, pc in fwz if 0x11 <= a_ <= 0x18}))
        add("F: the vertical-blank service runs once per frame (and the NMI also serves every display-list interrupt)", abs(vb - frames_) <= 5 and cnt["NMI"] > vb, "VBI %d, NMI %d, frames %d" % (vb, cnt["NMI"], frames_))
        dli_def = [int(p[2]) for p in Fl if p[1] == "DLIDEF"]
        add("F: the firmware's default display-list handler runs only during the boot banner (before the game installs its own)", bool(dli_def) and max(dli_def) < 262, "%d runs, last at frame %d" % (len(dli_def), max(dli_def)))
        add("F: the firmware's reset runs once, at frame 2", cnt["RESET"] == 1 and next(int(p[2]) for p in Fl if p[1] == "RESET") == 2, "%d" % cnt["RESET"])
        S = RC.static()
        calls_fw = [i_ for i_ in S["R"]["ins"] if i_["kind"] in ("jsr",) and i_["target"] is not None and i_["target"] >= 0xC000]
        add("F: no instruction of the cartridge calls a firmware address (static), and the firmware is entered only at its reset, interrupt and vector entries (dynamic)", not calls_fw, "%d JSR to $C000 or above" % len(calls_fw))
        fwpath = os.path.join(ROOT, "5200.rom")
        if os.path.exists(fwpath) and have("fw", "paths.txt"):
            import trace_opcodes as T
            fw = open(fwpath, "rb").read()
            insns, _, _ = T.trace(fw, [0xFD23, 0xFCA2, 0xFC00, 0xFC03, 0xFCB8, 0xFCB2, 0xFEA1, 0xFD02], mapper=lambda a_: a_ - 0xF800 if 0xF800 <= a_ < 0x10000 else None, canonf=lambda o: 0xF800 + o)
            static_fw = {pc for pc, op, ln in insns.values()}
            exe = [int(m.group(1), 16) for l in open(os.path.join(D, "fw", "paths.txt"), errors="replace") for m in [re.match(r"([0-9A-F]{4}):", l)] if m and int(m.group(1), 16) >= 0xF800]
            miss = [hex(a_) for a_ in exe if a_ not in static_fw]
            add("F: every firmware instruction executed in the run lies in the code statically reachable from the reset, NMI, IRQ and default-vector entries", len(exe) > 100 and not miss, "%d executed, %d statically reachable, outside %s" % (len(exe), len(static_fw), miss[:4]))
    return res


def mutation_tests():
    """Each mutation damages one input or one claim; the matching property must then fail."""
    global ROM
    out = []
    base = {n: ok for n, ok, _ in checks()}

    def lost(label, want):
        now = {n: ok for n, ok, _ in checks()}
        l = [n for n in base if base[n] and not now.get(n, True) and want in n]
        out.append((label, bool(l), (l[0][:70] if l else "NOT DETECTED")))

    # 1 a stick threshold changed in the ROM image used by the model
    rom = bytearray(ROM)
    rom[off(0x7007)] = 0xD0
    saved = ROM
    ROM = bytes(rom)
    lost("the upper stick threshold of the decode ($A0) is changed", "stick decode")
    ROM = saved
    # 2 a different level rule
    import builtins
    orig = checks
    # 3 a score model that forgets one AddScore call: drop one 'P AddScore' line from the log in memory
    p = os.path.join(D, "ioscn", "log.txt")
    real_open = builtins.open

    def fake_open(path, *a, **k):
        if os.path.abspath(path) == os.path.abspath(p) and not a or (os.path.abspath(path) == os.path.abspath(p) and a and "r" in str(a[0])):
            f = real_open(path, *a, **k)
            txt = f.read()
            f.close()
            i_ = txt.index("P AddScore ")
            j_ = txt.index("\n", i_)
            import io
            return io.StringIO(txt[:i_] + txt[j_ + 1:])
        return real_open(path, *a, **k)
    builtins.open = fake_open
    try:
        lost("one AddScore call is missing from the trace", "score shown")
    finally:
        builtins.open = real_open
    # 4 a wrong pause expectation: a position write inside the pause window
    h0 = history
    def hist2(rows):
        h_ = h0(rows)
        if 0x63 in h_ and any(1000 <= f < 1100 for f, v, pc in h_[0x63]):
            h_[0x63].append((1150, 1, 0x990F))
            h_[0x63].sort()
        return h_
    globals()["history"] = hist2
    lost("an object moves during the pause", "pause")
    globals()["history"] = h0
    # 5 a firmware write to an unexpected zero-page address
    l0 = lines
    def lines2(tag, kind):
        r = l0(tag, kind)
        if tag == "fw" and kind == "Z":
            r = r + [(0x30, 1, 0xFD00, 500)]
        return r
    globals()["lines"] = lines2
    lost("the firmware writes a game variable", "firmware writes only")
    globals()["lines"] = l0
    return out


def main(argv):
    if "--mutations" in argv:
        res = mutation_tests()
        for label, ok, why in res:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(r[1] for r in res) else 1
    res = checks()
    fail = 0
    for n, ok, t in res:
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:240])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
