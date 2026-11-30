#!/usr/bin/env python3
"""Main execution loop reconstruction (Stage 62): the pass structure checked against the traced game.

Usage: python -I tools/mainloop.py [--check] [--mutations] [--doc]
Runs: `python -I tools/dynamic.py cycles` (pass starts and ends with the CPU cycle) and the Step 31 run `corr`.
The static facts come from the ROM: the loop is `$850B-$854C`; a pass starts at `$8511` (after the wait for FrameWait),
ends at one of the four jumps back (`$8523` pause, `$853F` title step, `$8547` and `$854C` game step).
"""
import os
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import correlate as CO  # noqa: E402
import runtime_check as RC  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "analysis", "step29")
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
START_SITE, END_SITES = 0x8511, {0x8523: "pause", 0x853F: "title step", 0x8547: "game step (C3 set)", 0x854C: "game step"}
INJECTION_FRAMES = {700, 701}      # the frame whose vertical-blank handler is replaced by the injected START


def have(*p):
    return os.path.exists(os.path.join(D, *p))


def passes(tag="cycles"):
    """[(start frame, start cycle, end frame, end cycle, end site)] from the traced starts and ends."""
    out, cur = [], None
    for l in open(os.path.join(D, tag, "log.txt"), errors="replace"):
        p = l.split()
        if not p:
            continue
        if p[0] == "B" and len(p) >= 3:
            cur = (int(p[1]), int(p[2]))
        elif p[0].startswith("E") and len(p[0]) == 5 and len(p) >= 3 and cur is not None:
            try:
                site = int(p[0][1:], 16)
            except ValueError:
                continue
            if site in END_SITES:
                out.append((cur[0], cur[1], int(p[1]), int(p[2]), site))
                cur = None
    return out


def de_writes(tag="corr"):
    """The values written to PassCounter ($DE): the INC logs the old and then the new value; keep the last of each frame."""
    out = {}
    for l in open(os.path.join(D, tag, "log.txt"), errors="replace"):
        p = l.split()
        if len(p) >= 5 and p[0] == "Z" and int(p[1], 16) == 0xDE:
            out[int(p[4])] = int(p[2], 16)
    return out


def phase_of(f):
    if f < 700:
        return "title screen (TitleState 2)"
    if f < 964:
        return "new game set-up and start jingle"
    if f < 1475:
        return "play, first board"
    if f < 2072:
        return "board-cleared sequence and intermission (second clear)"
    return "play, third board"


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    if have("cycles", "log.txt"):
        P = passes()
        starts = [p[0] for p in P]
        gaps = Counter(b - a for a, b in zip(starts, starts[1:]))
        long_ = [(a, b) for a, b in zip(starts, starts[1:]) if b - a != 1]
        ok1 = len(P) > 1000 and gaps[1] >= len(P) - 4 and len(long_) == 2 and long_[0][0] in (699, 700) and 700 < long_[0][1] <= 705 and long_[1][1] - long_[1][0] > 500
        add("M: exactly one main-loop pass per frame, with two exceptions: the new-game set-up after START (frames 699-704) and the intermission, which runs inside one pass (about 595 frames)", ok1,
            "%d passes in frames %d-%d, gaps %s, longer gaps %s" % (len(P), starts[0], starts[-1], dict(gaps), long_))
        over = [(p, q) for p, q in zip(P, P[1:]) if p[3] >= q[1]]
        add("M: every pass ends before the next one starts (a pass never overruns its frame; the frame number changes inside a pass because it starts in the vertical blank)", not over, "%d passes, %d overruns %s" % (len(P) - 1, len(over), over[:2]))
        ends = Counter(p[4] for p in P)
        title_ok = all(p[4] == 0x853F for p in P if p[0] < 700)
        game_ok = all(p[4] in (0x8547, 0x854C) for p in P if p[0] > 705)
        add("M: title passes end at the title-step jump ($853F), game passes at the game-step jumps ($8547/$854C); the pause jump ($8523) does not occur here", title_ok and game_ok and ends[0x8523] == 0,
            "end sites %s" % {hex(k): v for k, v in sorted(ends.items())})
        share = [((p[3] - p[1]) / (q[1] - p[1]), p[0]) for p, q in zip(P, P[1:]) if q[0] - p[0] <= 50]   # the intermission pass lasts until its end by definition
        worst = max(share)
        add("M: every pass uses less than the CPU cycles between its start and the next one's (the busiest pass is below 100%)", worst[0] < 1.0,
            "busiest pass %.1f%% of its frame period (frame %d), mean %.1f%%" % (100 * worst[0], worst[1], 100 * sum(x for x, f in share) / len(share)))
        dw = de_writes()
        rs = sorted(e[2] for e in CO.events("corr") if e[0] == "E" and e[1] == 0x8DBB)
        k = [f for f in sorted(dw) if 270 <= f < 2600]
        odd = [(a, b, dw[a], dw[b]) for a, b in zip(k, k[1:]) if (dw[b] - dw[a]) & 0xFF != 1 or b - a != 1]
        resets = [o for o in odd if dw[o[1]] in (0, 1) and any(abs(o[1] - r) <= 4 for r in rs)]
        add("M: PassCounter advances by exactly one per pass and is cleared only by the round set-up ($8DBB)", len(odd) == len(resets) and len(k) > 2000,
            "%d passes, %d exceptions, all clears at round set-ups %s: %s" % (len(k), len(odd), rs, odd))
    if have("corr", "log.txt"):
        ev = CO.events("corr")
        sites = [e for e in ev if e[0] == "X" and CO.MAIN_LO <= e[2] < CO.MAIN_HI]
        bad = [e for e in sites if e[4][4] != 0xFF]
        add("M: every call from the main loop returns with the stack pointer back at $FF (the loop resets it with TXS at every pass)", sites and not bad, "%d returns, %d with another stack pointer" % (len(sites), len(bad)))
        # gated routines: all writes of $8C28 and $8D75 happen in passes with PassCounter & 15 == 0
        S = CO.static()
        st, wr = {}, defaultdict(Counter)
        for e in ev:
            if e[0] == "Z":
                st[e[1]] = e[2]
                f = S["func_of"].get(CO.off(e[3])) if 0x4000 <= e[3] < 0xC000 else None
                if f in (0x8C28, 0x8D75, 0x94F7) and e[3] > f + 8:
                    wr[f][st.get(0xDE, -1) & 15] += 1
        ok = all(len(c) == 1 for c in wr.values()) and len(wr) >= 2
        add("M: the sixteenth-pass routines $8C28, $8D75 and $94F7 do their work in passes of one residue of PassCounter mod 16 only", ok,
            "%s" % {hex(f): dict(c) for f, c in wr.items()})
    return res


def gamestep_table():
    """The calls made from GameStep ($87D3) in the traced game, in address order, with the share of passes that make them."""
    ev = CO.events("corr")
    S = CO.static()
    passes_ = sum(1 for e in ev if e[0] == "X" and e[1] == 0x87D3 and e[2] == 0x8542)
    cnt = Counter((e[2], e[1]) for e in ev if e[0] == "X" and S["func_of"].get(CO.off(e[2])) == 0x87D3)
    rows = []
    for (site, callee), n in sorted(cnt.items()):
        nm = A.CODE_NAMES.get(callee, (None,))[0]
        rows.append((site, callee, nm or "-", n, 100.0 * n / passes_))
    return passes_, rows


def main(argv):
    if "--gamestep" in argv:
        n, rows = gamestep_table()
        print("| Call site | Callee | Name | Calls | Per pass |")
        print("|---|---|---|---|---|")
        for site, callee, nm, c, pct in rows:
            print("| `$%04X` | `$%04X` | %s | %d | %.0f%% |" % (site, callee, "`%s`" % nm if nm != "-" else "-", c, pct))
        print("(%d GameStep passes traced)" % n)
        return 0
    if "--doc" in argv:
        P = passes()
        by = defaultdict(list)
        for p, q in zip(P, P[1:]):
            by[phase_of(p[0])].append((p[3] - p[1], q[1] - p[1]))
        print("| Phase | Passes | Mean CPU cycles used | Maximum used | Mean cycles per pass period | Mean share | Largest share |")
        print("|---|---|---|---|---|---|---|")
        for k in ("title screen (TitleState 2)", "new game set-up and start jingle", "play, first board", "board-cleared sequence and intermission (second clear)", "play, third board"):
            v = by.get(k)
            if v:
                print("| %s | %d | %.0f | %d | %.0f | %.1f%% | %.1f%% |" % (k, len(v), sum(a for a, b in v) / len(v), max(a for a, b in v), sum(b for a, b in v) / len(v),
                                                                       100 * sum(a / b for a, b in v) / len(v), 100 * max(a / b for a, b in v)))
        return 0
    if "--mutations" in argv:
        out = []
        base = {n: ok for n, ok, _ in checks()}
        g = globals()

        def lost(label, want):
            now = {n: ok for n, ok, _ in checks()}
            l = [n for n in base if base[n] and not now.get(n, True) and want in n]
            out.append((label, bool(l), l[0][:70] if l else "NOT DETECTED"))
        orig = passes

        def p2():
            r = orig()
            r[300] = (r[300][0], r[300][1], r[300][2], r[300][3] + 30000, r[300][4])
            return r
        g["passes"] = p2
        lost("a pass is made to run 30,000 cycles longer", "ends before the next one starts")
        g["passes"] = orig

        def p3():
            r = orig()
            return r[:300] + r[302:]
        g["passes"] = p3
        lost("two passes are missing from the trace", "one main-loop pass per frame")
        g["passes"] = orig
        o2 = de_writes

        def d2():
            r = o2()
            f = sorted(r)[400]
            r[f] = (r[f] + 1) & 0xFF
            return r
        g["de_writes"] = d2
        lost("PassCounter jumps by two once", "PassCounter advances")
        g["de_writes"] = o2
        for label, ok, why in out:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:320])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
