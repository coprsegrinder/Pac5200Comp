#!/usr/bin/env python3
"""Runtime behaviour correlation (Stage 60): compare every dynamic observation with the static analysis.

Usage: python -I tools/correlate.py [--check] [--mutations] [--doc]
Reads the local runs of Steps 28-31 (analysis/step29/: corr, life, twop, lvl, probe, keys, play, regs, ...).
  --check      one PASS/FAIL line per property (exit 1 on a failure)
  --mutations  damage one input of each property family; the property must fail
  --doc        print the per-function correlation table (markdown, for docs/runtime-correlation.md)
"""
import os
import re
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import algorithms as AL  # noqa: E402
import annotations as A  # noqa: E402
import breakpoints as B  # noqa: E402
import runtime_check as RC  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "analysis", "step29")
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
off = B.off
RUNS_Z = ("corr", "life", "twop", "lvl", "probe", "keys", "clear", "clear2", "pellet")
MAIN_LO, MAIN_HI = 0x850B, 0x8545          # the main loop (frame wait to the jump back)


def have(*p):
    return os.path.exists(os.path.join(D, *p))


def events(tag):
    """The trace of one run in order: ('Z', addr, value, pc, frame), ('E', func, frame, regs) or ('X', func, site, frame, regs)."""
    out = []
    for l in open(os.path.join(D, tag, "log.txt"), errors="replace"):
        p = l.split()
        if not p:
            continue
        try:
            if p[0] == "Z" and len(p) >= 5:
                out.append(("Z", int(p[1], 16), int(p[2], 16), int(p[3], 16), int(p[4])))
            elif p[0] == "E" and len(p) >= 8:
                out.append(("E", int(p[1], 16), int(p[2]), [int(x, 16) for x in p[3:8]]))
            elif p[0] == "X" and len(p) >= 9:
                out.append(("X", int(p[1], 16), int(p[2], 16), int(p[3]), [int(x, 16) for x in p[4:9]]))
        except ValueError:
            pass
    return out


_S = {}


def static():
    if not _S:
        S = RC.static()
        _S["S"] = S
        _S["func_of"] = {off(i["addr"]): i["func"] for i in S["R"]["ins"]}
        _S["sig"] = S["sig"]
        _S["sites"] = {off(i["addr"]): off(i["target"]) for i in S["R"]["ins"] if i["kind"] == "jsr"}
        _S["site_addr"] = {off(i["addr"]): i["addr"] for i in S["R"]["ins"] if i["kind"] == "jsr"}
    return _S


def tok_ok(a, tokens):
    """Is the zero-page/low-RAM address `a` covered by the static write tokens of a function?"""
    for t in tokens:
        k, v = t.split(":")
        if k in ("z", "a"):
            b = int(v, 16)
            if k == "z" and b == a:
                return True
            if k == "a" and b <= a < b + 0x100:
                return True
    return False


def paired(ev, func, writes=None):
    """Yield (state at entry, entry regs, exit regs, state after, frame, writes made in the call) for every completed call of `func`.

    Entries and returns are paired by the stack pointer (S after the return = S at entry + 2).  `writes` is an
    optional set of addresses whose zero-page writes inside the call are collected.
    """
    st, pend = {}, []
    for e in ev:
        if e[0] == "Z":
            st[e[1]] = e[2]
            if writes is not None and pend and e[1] in writes:
                pend[-1]["w"][e[1]] = e[2]
        elif e[0] == "E" and e[1] == func:
            # a call at stack pointer S means every pending call at S or deeper (smaller S) has ended already
            pend[:] = [p for p in pend if p["regs"][4] > e[3][4]]
            pend.append({"st": dict(st), "regs": e[3], "frame": e[2], "w": {}})
        elif e[0] == "X" and e[1] == func:
            for k in range(len(pend) - 1, -1, -1):
                if (pend[k]["regs"][4] + 2) & 0xFF == e[4][4]:
                    p = pend[k]
                    del pend[k:]
                    yield p["st"], p["regs"], e[4], dict(st), p["frame"], p["w"]
                    break


def ghost_checks(ev):
    """Live check of UpdateGhostTargets $9A06 against the Step 27 model."""
    calls, bad, rnd_ok, rnd_n = 0, [], 0, 0
    for s0, r0, r1, s1, frame, w in paired(ev, 0x9A06, set(range(0xA0, 0xA8))):
        de = s0.get(0xDE)
        if de is None or de & 1:
            continue
        g = (de & 6) >> 1
        mode = s0.get(0xAC + g, 0)
        pac = (s0.get(0x6C, 0), s0.get(0x67, 0))
        gh = (s0.get(0x68 + g, 0), s0.get(0x63 + g, 0))
        e7 = s0.get(0xE7, 0)
        d71 = s0.get(0x71, 0)
        gx, gy = w.get(0xA0 + g), w.get(0xA4 + g)
        calls += 1
        if g == 3 and mode == 2 and e7 != 0 and not (abs(gh[1] - pac[1]) >= 0x50 or abs(gh[0] - pac[0]) >= 0x50):
            rnd_n += 1
            if gx is not None and gy is not None and gy == ROM[off(0x8386 + gx)]:
                rnd_ok += 1
            else:
                bad.append((frame, "random", gx, gy))
            continue
        want = AL.ghost_model(ROM, g, mode, e7, pac, gh, d71, 0)
        if want is None:
            if gx is not None or gy is not None:
                bad.append((frame, g, "wrote where unchanged expected", gx, gy))
        else:
            cur = (s0.get(0xA0 + g, 0), s0.get(0xA4 + g, 0))
            got = (gx if gx is not None else cur[0], gy if gy is not None else cur[1])
            if got != want:
                bad.append((frame, g, mode, e7, got, want))
    return calls, bad, rnd_n, rnd_ok


def grid():
    ys = [ROM[off(0x9BC6 + i)] for i in range(10)]
    xs = [ROM[off(0x9BD0 + i)] for i in range(10)]
    tab = [ROM[off(0x9416 + i)] for i in range(154)] + [0] * 6
    return ys, xs, tab


def junction_model(obj, ax, ay, mode):
    ys, xs, tab = grid()
    if ay not in ys or ax not in xs:
        return 0
    raw = tab[ys.index(ay) * 16 + xs.index(ax)]
    if raw < 0x80:
        return raw
    v = raw & 0x0F
    if obj != 4 and mode == 2:
        v &= 0x0E
    return v


def junction_checks(ev):
    n, bad, ongrid = 0, [], 0
    for s0, r0, r1, s1, frame, w in paired(ev, 0x93CF):
        obj = r0[1]
        ax, ay, mode = s0.get(0x68 + obj, 0), s0.get(0x63 + obj, 0), (s0.get(0xAC + obj, 0) if obj < 4 else 0)
        want = junction_model(obj, ax, ay, mode)
        n += 1
        ongrid += want != 0
        if r1[0] != want:
            bad.append((frame, obj, ax, ay, mode, r1[0], want))
    return n, bad, ongrid


def digits(vals):
    return int("".join(str(v - 0x10) if v >= 0x10 else "0" for v in vals))


def score_checks(ev):
    n, bad = 0, []
    for s0, r0, r1, s1, frame, w in paired(ev, 0x935C):
        base = 0x202A if s0.get(0x33, 0) == 0 else 0x2047
        before = digits([s0.get(base + i, 0) for i in range(6)])
        add = int("".join(str(s0.get(0x72 + i, 0)) for i in range(6)))
        after = digits([s1.get(base + i, 0) for i in range(6)])
        n += 1
        if after != (before + add) % 10 ** 6:
            bad.append((frame, before, add, after))
    return n, bad


def hiscore_checks(ev):
    n, bad = 0, []
    for s0, r0, r1, s1, frame, w in paired(ev, 0x8B23):
        x = r0[1]
        player = digits([s0.get(0x2000 + x + i, 0) for i in range(6)])
        hi0 = digits([s0.get(0x2039 + i, 0) for i in range(6)])
        hi1 = digits([s1.get(0x2039 + i, 0) for i in range(6)])
        n += 1
        if hi1 != max(player, hi0):
            bad.append((frame, x, player, hi0, hi1))
    return n, bad


def main_order(ev):
    """The main loop's call sites, in the order observed, split into passes where the address wraps; every pass
    must be ascending (the static order) and begin with the first UpdateHighScore call (`$8528`)."""
    S = static()
    seq = [e[2] for e in ev if e[0] == "X" and MAIN_LO <= e[2] < MAIN_HI]
    passes, cur = [], []
    for site in seq:
        if cur and site <= cur[-1]:
            passes.append(cur)
            cur = []
        cur.append(site)
    if cur:
        passes.append(cur)
    bad = [p for p in passes if p[0] != 0x8528 or (len(p) > 1 and p[1] != 0x852D)]
    static_sites = sorted(a for o, a in S["site_addr"].items() if MAIN_LO <= a < MAIN_HI)
    return len(passes), bad, static_sites, {x for x in seq}


def path_functions(tag):
    S = static()
    ex = set()
    if not have(tag, "paths.txt"):
        return ex
    for l in open(os.path.join(D, tag, "paths.txt"), errors="replace"):
        m = re.match(r"([0-9A-F]{4}):", l)
        if m and 0x4000 <= int(m.group(1), 16) < 0xC000:
            ex.add(off(int(m.group(1), 16)))
    return ex


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    S = static()
    sig, func_of = S["sig"], S["func_of"]
    runs = [t for t in RUNS_Z if have(t, "log.txt")]

    # C1 observed zero-page / low-RAM writes of every function are inside its static write set
    obs = defaultdict(set)
    nwr = 0
    for t in runs:
        for e in events(t):
            if e[0] == "Z" and 0x4000 <= e[3] < 0xC000 and e[3] != 0x85D1:  # a write logged at $85D1 is the debugger's injection
                f = func_of.get(off(e[3]))
                if f is not None:
                    obs[f].add(e[1])
                    nwr += 1
    bad = [(hex(f), hex(a)) for f, s in obs.items() for a in s if not tok_ok(a, sig[f]["writes"])]
    add("C: every observed write to zero page or the score lines is inside the static write set of the function that made it", nwr > 10000 and not bad,
        "%d writes by %d functions in %d runs, outside the static set %s" % (nwr, len(obs), len(runs), bad[:4]))

    # C2 every observed call is a static JSR site (steps 29-31 traces)
    seen_sites = Counter()
    bad = []
    for t in ("corr", "regs"):
        if have(t, "log.txt"):
            for e in events(t):
                if e[0] == "X":
                    site = off(e[2])
                    if S["sites"].get(site) != off(e[1]):
                        bad.append((hex(e[2]), hex(e[1])))
                    seen_sites[site] += 1
    add("C: every observed return belongs to a static JSR site of that function", seen_sites and not bad, "%d sites seen of %d static, exceptions %s" % (len(seen_sites), len(S["sites"]), bad[:3]))

    if have("corr", "log.txt"):
        ev = events("corr")
        n, bad, rn, rok = ghost_checks(ev)
        add("C: UpdateGhostTargets $9A06 in the running game equals the Step 27 model (every even pass, one ghost)", n > 200 and not bad,
            "%d live calls compared, %d differ %s; ghost 3 random case: %d/%d consistent with the program-byte table" % (n, len(bad), bad[:2], rok, rn))
        n, bad, ong = junction_checks(ev)
        add("C: JunctionDirections $93CF in the running game equals the model (grid lookup, ghost restriction)", n > 500 and not bad,
            "%d calls, %d on a grid point, %d differ %s" % (n, ong, len(bad), bad[:2]))
        n, bad = score_checks(ev)
        add("C: AddScore $935C adds ScoreAdd to the score line exactly (every call)", n > 20 and not bad, "%d calls, %d differ %s" % (n, len(bad), bad[:2]))
        n, bad = hiscore_checks(ev)
        add("C: UpdateHighScore $8B23 leaves the high score equal to max(player, high score) (every call)", n > 500 and not bad, "%d calls, %d differ %s" % (n, len(bad), bad[:2]))
        n, bad, ss, seen = main_order(ev)
        add("C: every main-loop pass calls its subroutines in the static address order and begins with the two UpdateHighScore calls", n > 500 and not bad, "%d passes, %d out of order; sites seen %s of %s" % (n, len(bad), sorted(hex(x) for x in seen), [hex(x) for x in ss]))

    # C-level: the round initialisation $8DBB loads $57-$5D from the level table
    rounds, bad_lp, classes = 0, [], set()
    for t in ("life", "lvl", "twop"):
        if not have(t, "log.txt"):
            continue
        st = {}
        for e in events(t):
            if e[0] != "Z":
                continue
            st[e[1]] = e[2]
            if e[3] in (0x8DD0, 0x8DD5, 0x8DDA, 0x8DDF, 0x8DE4, 0x8DE9, 0x8DEE):
                k = (0x8DD0, 0x8DD5, 0x8DDA, 0x8DDF, 0x8DE4, 0x8DE9, 0x8DEE).index(e[3])
                want = ROM[off(0x9AD4 + 4 * k + st.get(0xE6, 0))]
                classes.add((t, st.get(0xE6, 0), st.get(0x23, 0)))
                rounds += k == 0
                if e[2] != want:
                    bad_lp.append((t, e[4], hex(e[1]), e[2], want))
    add("C: every round initialisation ($8DBB) loads $57-$5D from LevelParams column k, row $E6, exactly", rounds >= 6 and not bad_lp,
        "%d rounds, %d mismatches; (run, $E6, level) seen: %s" % (rounds, len(bad_lp), sorted(classes)))
    # C-2P: player switch in a two-player game
    if have("twop", "log.txt"):
        h = defaultdict(list)
        for e in events("twop"):
            if e[0] == "Z":
                h[e[1]].append((e[4], e[2], e[3]))
        cp = [(f, v) for f, v, pc in h[0x33] if f > 10 and v == 1]
        d48 = [f for f, v, pc in h[0x2D] if v == 48]
        l1 = [(f, v) for f, v, pc in h[0x35] if f > 800 and v == 2]
        ok = bool(cp and d48 and l1) and 48 <= cp[0][0] - d48[0] <= 50 and l1[0][0] - cp[0][0] <= 2
        add("C: in a two-player game the player switches 49 frames after the death delay starts (counter $2D from 48), and the second player's life count drops in the same frame",
            ok, "delay starts %s, CurrentPlayer 1 at %s, PlayerLives[1] 2 at %s" % (d48[:1], cp[:1], l1[:1]))
    # C-clear: the scripted board clear (dot counter forced to $0103, then one more dot)
    if have("clear", "log.txt"):
        h = defaultdict(list)
        for e in events("clear"):
            if e[0] == "Z":
                h[e[1]].append((e[4], e[2], e[3]))
        flag = [(f, v, pc) for f, v, pc in h[0x2E] if f > 900]
        cnt4 = [f for f, v, pc in h[0x3C] if v == 4 and pc == 0x9279 and f > 990]
        def last_per_pc(rows):
            """INC/DEC log the old value and then the new one (read-modify-write): keep the last write of each run of one instruction."""
            out = []
            for f, v, pc in rows:
                if out and out[-1][2] == pc and out[-1][0] == f:
                    out[-1] = (f, v, pc)
                else:
                    out.append((f, v, pc))
            return out
        lvl = last_per_pc([(f, v, pc) for f, v, pc in h[0x38] if f > 900])
        lives = last_per_pc([(f, v, pc) for f, v, pc in h[0x34] if 1000 < f < 1300])
        ok = (bool(flag) and flag[0][1] == 1 and flag[0][2] == 0x928D and cnt4 and flag[0][0] == cnt4[0] and flag[1][1] == 0 and flag[1][2] == 0x8CA4
              and lvl and lvl[0][1] == 1 and lvl[0][2] == 0x8C9A and lvl[0][0] == flag[1][0]
              and [(v, pc) for f, v, pc in lives] == [(3, 0x8C98), (2, 0x8D34)])
        add("C: the board-cleared sequence runs as the code says: flag $2E set at $928D by the 260th dot, 187 frames later $38 is incremented ($8C9A), the flag is cleared ($8CA4), lives +1 ($8C98) then the round start -1 ($8D34)",
            ok, "flag %s, counter 4 at %s, $38 %s, lives %s" % (flag[:2], cnt4[:1], lvl[:1], [(f, v) for f, v, pc in lives]))
    # C-seq: SoundSequencerStep in the intermission
    if have("seq", "log.txt"):
        L = open(os.path.join(D, "seq", "log.txt"), errors="replace").read().splitlines()
        calls = [int(l.split()[1]) for l in L if l.startswith("S ")]
        rec = defaultdict(dict)
        for l in L:
            p = l.split()
            if p[0] == "H" and len(p) >= 5 and 0x73F2 <= int(p[3], 16) <= 0x7404:
                rec[int(p[4])][int(p[3], 16)] = int(p[2], 16)
        frames = sorted(rec)
        gaps = Counter(b - a_ for a_, b in zip(frames, frames[1:]))
        # the cutscene code restarts the music after record $3C (cmp #$3C at $7368): the index wraps to 0 one frame later
        want = [[ROM[off(0x7EE0 + 4 * (i % 60) + k)] for k in range(4)] for i in range(len(frames))]
        got = [[rec[f].get(pc) for pc in (0x73F2, 0x73F8, 0x73FE, 0x7404)] for f in frames]
        add("C: the sound sequencer $73E3 runs once per frame in the intermission and plays one record of SoundRecords every fifth call, in table order, restarting after 60 records",
            len(calls) > 500 and len(set(calls)) == len(calls) and gaps[5] >= len(frames) - 3 and gaps[1] <= 2 and got == want,
            "%d calls in %d frames, %d records, gaps between records %s, records equal the ROM table: %s" % (len(calls), len(set(calls)), len(frames), dict(gaps), got == want))
    # C3 coverage: union of all runs
    ex = set()
    for t in ("play", "twop", "lvl", "clear", "clear2", "pellet"):
        ex |= path_functions(t)
    for t in ("corr", "regs"):
        if have(t, "log.txt"):
            for e in events(t):
                if e[0] == "E":
                    ex.add(off(e[1]))
    funcs = {off(f["entry"]) for f in RC.static()["R"]["fj"]["functions"]}
    hit = funcs & ex
    unreached = sorted(f for f in funcs - ex)
    add("C: the union of all scenarios executes most functions; the rest is listed", len(hit) >= 101, "%d of %d functions executed; not executed: %s" % (len(hit), len(funcs), [hex(f + (0x4000 if f < 0x2000 else 0x6000)) for f in unreached]))
    return res


def table():
    S = static()
    sig = S["sig"]
    R = S["S"]["R"]
    ex = defaultdict(int)
    for t in ("corr", "regs"):
        if have(t, "log.txt"):
            for e in events(t):
                if e[0] == "E":
                    ex[off(e[1])] += 1
    paths = set()
    for t in ("play", "twop", "lvl", "clear", "clear2", "pellet"):
        paths |= path_functions(t)
    zw = defaultdict(set)
    for t in RUNS_Z:
        if have(t, "log.txt"):
            for e in events(t):
                if e[0] == "Z" and 0x4000 <= e[3] < 0xC000:
                    f = S["func_of"].get(off(e[3]))
                    if f is not None:
                        zw[f].add(e[1])
    rows = []
    for f in sorted(R["fj"]["functions"], key=lambda x: x["entry"]):
        e = f["entry"]
        nm = A.CODE_NAMES.get(e, (None,))[0]
        s = sig[e]
        rows.append((e, nm or "-", f["bytes"], s["call_sites"], ex.get(off(e), 0), off(e) in paths or ex.get(off(e), 0) > 0, len(zw.get(e, ())), len([w for w in s["writes"] if w[0] in "za"])))
    return rows


def mutation_tests():
    out = []
    base = {n: ok for n, ok, _ in checks()}

    def lost(label, want):
        now = {n: ok for n, ok, _ in checks()}
        l = [n for n in base if base[n] and not now.get(n, True) and want in n]
        out.append((label, bool(l), (l[0][:70] if l else "NOT DETECTED")))
    S = static()
    sig = S["sig"]
    # 1 a function loses one of its static write tokens (one that is observed)
    e0 = None
    for t in RUNS_Z:
        if have(t, "log.txt"):
            for e in events(t):
                if e[0] == "Z" and 0x4000 <= e[3] < 0xC000 and S["func_of"].get(off(e[3])) in sig:
                    f = S["func_of"][off(e[3])]
                    if 0x20 <= e[1] < 0x100 and any(w == "z:%04X" % e[1] for w in sig[f]["writes"]):
                        e0 = (f, e[1])
                        break
        if e0:
            break
    f, a = e0
    saved = list(sig[f]["writes"])
    sig[f]["writes"] = [w for w in saved if w != "z:%04X" % a and not (w.startswith("a:") and int(w[2:], 16) <= a < int(w[2:], 16) + 0x100)]
    lost("a static write token of a function is removed", "static write set")
    sig[f]["writes"] = saved
    # 2 a changed constant in the ghost model (ROM byte of the corner table used by the model)
    global ROM
    rom = bytearray(ROM)
    rom[off(0x9D19)] ^= 0x10
    ROM = bytes(rom)
    old = AL.ROM if hasattr(AL, "ROM") else None
    lost("a byte of the ghost corner table differs", "UpdateGhostTargets")
    ROM = bytes(ROM[:off(0x9D19)]) + bytes([ROM[off(0x9D19)] ^ 0x10]) + ROM[off(0x9D19) + 1:]
    # 3 the junction grid with a changed direction mask
    rom = bytearray(ROM)
    rom[off(0x9416 + 17)] ^= 0x01
    ROM = bytes(rom)
    lost("a direction mask of the junction table differs", "JunctionDirections")
    ROM = bytes(ROM[:off(0x9416 + 17)]) + bytes([ROM[off(0x9416 + 17)] ^ 0x01]) + ROM[off(0x9416 + 17) + 1:]
    # 4 the score model with a wrong digit weight: drop one Z write of the score line from the stream
    orig = events

    def ev2(tag):
        r = orig(tag)
        if tag == "corr":
            for i, e in enumerate(r):
                if e[0] == "Z" and 0x202A <= e[1] <= 0x202F and e[2] >= 0x11 and e[4] > 1000:
                    r[i] = e[:2] + (e[2] + 1,) + e[3:]
                    break
        return r
    globals()["events"] = ev2
    lost("one digit written to the score line has a wrong value", "AddScore")
    globals()["events"] = orig
    # 5 main-loop order: swap two sites in the stream
    def ev3(tag):
        r = orig(tag)
        if tag == "corr":
            idx = [i for i, e in enumerate(r) if e[0] == "X" and MAIN_LO <= e[2] < MAIN_HI]
            if len(idx) > 10:
                r[idx[4]], r[idx[5]] = r[idx[5]], r[idx[4]]
        return r
    globals()["events"] = ev3
    lost("two main-loop calls are swapped", "static address order")
    globals()["events"] = orig
    return out


def main(argv):
    if "--doc" in argv:
        print("| Function | Name | Bytes | Static call sites | Entries seen (corr+regs) | Executed in any run | ZP/line addresses written (observed / static) |")
        print("|---|---|---|---|---|---|---|")
        for e, nm, by, cs, n, ex, zo, zs in table():
            print("| `$%04X` | %s | %d | %d | %d | %s | %d / %d |" % (e, "`%s`" % nm if nm != "-" else "-", by, cs, n, "yes" if ex else "**no**", zo, zs))
        return 0
    if "--mutations" in argv:
        res = mutation_tests()
        for label, ok, why in res:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(r[1] for r in res) else 1
    res = checks()
    fail = 0
    for n, ok, t in res:
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:300])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
