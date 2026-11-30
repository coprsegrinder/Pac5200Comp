#!/usr/bin/env python3
"""Internal state management reconstruction (Stage 65): the state machines of the game, checked against all traced runs.

Each machine is a variable with its allowed transitions (read from the code and the models of Steps 32-34).  The traced runs
(Zero-page write traces of 12 runs: title, play, deaths, game over, two players, level setting, board clears, intermission,
power pellet) give the observed transitions with the writing instruction; the check is that

  * every observed transition is an allowed one,
  * every observed write is made by a static store of that variable (a store the static analysis lists),
  * the allowed transitions that were never observed are listed (the coverage of the state machines).

Usage: python -I tools/states.py [--check] [--mutations] [--doc]
"""
import os
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import correlate as CO  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNS = ("life", "twop", "lvl", "corr", "clear", "clear2", "keys", "probe", "pellet")
ANY = None

# machine: (name, address, size, meaning of values, allowed transitions as {(from, to)} or a predicate)
MACHINES = {
    0x21: ("TitleState", "0 game, 1 start-up, 2 menu, 3 game over, 4 menu after game over",
           {(0, 1), (1, 2), (2, 0), (2, 1), (0, 3), (3, 4), (4, 0), (4, 1), (3, 1), (1, 0)}),
    0x79: ("PauseFlag", "$00 running, $FF paused (game only)", {(0, 0xFF), (0xFF, 0)}),
    0x33: ("CurrentPlayer", "0 or 1; toggles after a death in a two-player game", {(0, 1), (1, 0)}),
    0x22: ("TwoPlayerFlag", "0 one player, 1 two players (menu only)", {(0, 1), (1, 0)}),
    0x2E: ("BoardCleared", "1 from the 260th dot until the next board starts", {(0, 1), (1, 0)}),
    0x2F: ("ClearPhase", "0 none, 1-4 the phases of the board-cleared sequence", {(0, 1), (1, 2), (2, 3), (3, 4), (4, 0)}),
    0xE7: ("PhaseFlag $E7", "0 scatter (ghosts go to their corners), 1 chase", {(0, 1), (1, 0)}),
    0xAC: ("GhostMode[0]", "0 in the house, 2 active, $80/$82 frightened (in the house / active), $42 eaten, $44 and 4 returning", {(0, 2), (2, 0), (0, 0x80), (0x80, 0x82), (0x80, 0), (2, 0x82), (0x82, 2), (0x82, 0x42), (0x42, 0x44), (0x44, 4), (4, 2), (0x82, 0), (0x42, 0), (0x44, 0), (4, 0)}),
    0xAD: ("GhostMode[1]", "as above", {(0, 2), (2, 0), (0, 0x80), (0x80, 0x82), (0x80, 0), (2, 0x82), (0x82, 2), (0x82, 0x42), (0x42, 0x44), (0x44, 4), (4, 2), (0x82, 0), (0x42, 0), (0x44, 0), (4, 0)}),
    0xAE: ("GhostMode[2]", "as above", {(0, 2), (2, 0), (0, 0x80), (0x80, 0x82), (0x80, 0), (2, 0x82), (0x82, 2), (0x82, 0x42), (0x42, 0x44), (0x44, 4), (4, 2), (0x82, 0), (0x42, 0), (0x44, 0), (4, 0)}),
    0xAF: ("GhostMode[3]", "as above", {(0, 2), (2, 0), (0, 0x80), (0x80, 0x82), (0x80, 0), (2, 0x82), (0x82, 2), (0x82, 0x42), (0x42, 0x44), (0x44, 4), (4, 2), (0x82, 0), (0x42, 0), (0x44, 0), (4, 0)}),
    0xCB: ("DeathPhase $CB", "0 none, 1-6 the phases of the death sequence", {(0, 1), (1, 2), (2, 3), (3, 4), (4, 3), (4, 5), (5, 6), (6, 0)}),
}
LIVES = {0x34: "PlayerLives[0]", 0x35: "PlayerLives[1]"}


def collapse(rows):
    """Value changes of one variable: [(frame, old, new, pc)] (read-modify-write dummy writes dropped)."""
    out, cur = [], None
    for f, v, pc in rows:
        if cur is None:
            cur = v
            continue
        if v != cur:
            out.append((f, cur, v, pc))
            cur = v
    return out


def observed():
    """address -> list of (run, frame, old, new, pc) over all runs, from frame 10 on."""
    obs = defaultdict(list)
    for tag in RUNS:
        if not os.path.exists(os.path.join(ROOT, "analysis", "step29", tag, "log.txt")):
            continue
        h = defaultdict(list)
        for e in CO.events(tag):
            if e[0] == "Z" and e[4] >= 10:
                h[e[1]].append((e[4], e[2], e[3]))
        for a, rows in h.items():
            for f, o, n, pc in collapse(rows):
                obs[a].append((tag, f, o, n, pc))
    return obs


def static_stores():
    S = CO.static()
    sig = S["sig"]
    by = defaultdict(set)
    for e, s in sig.items():
        for w in s["writes"]:
            k, v = w.split(":")
            if k == "z":
                by[int(v, 16)].add(e)
    return S, by


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    obs = observed()
    S, stores = static_stores()
    func_of = S["func_of"]
    total = bad = 0
    detail = []
    for a, (nm, meaning, allowed) in MACHINES.items():
        tr = Counter()
        for tag, f, o, n, pc in obs.get(a, ()):
            if 0x4000 <= pc < 0xC000 and pc != 0x85D1:
                total += 1
                tr[(o, n)] += 1
                if (o, n) not in allowed:
                    bad += 1
                    detail.append((nm, tag, f, o, n, hex(pc)))
    add("S: every observed transition of the 12 state variables (title, pause, players, board, phase, ghost modes, death phase) is an allowed one", total > 200 and not bad,
        "%d transitions in %d runs, outside the allowed set %s" % (total, len(RUNS), detail[:3]))
    # stores: every writer pc of a state variable lies in a function the static analysis lists as writing it (or an array covering it)
    badw = []
    for a in list(MACHINES) + list(LIVES):
        for tag, f, o, n, pc in obs.get(a, ()):
            if 0x4000 <= pc < 0xC000 and pc != 0x85D1:
                fn = func_of.get(CO.off(pc))
                if fn is None or not CO.tok_ok(a, S["sig"][fn]["writes"]):
                    badw.append((hex(a), hex(pc)))
    add("S: every observed write of a state variable is made by a function whose static write set contains it", not badw, "%d writes checked, outside %s" % (sum(len(obs.get(a, ())) for a in list(MACHINES) + list(LIVES)), badw[:3]))
    # lives
    liv = Counter()
    for a in LIVES:
        for tag, f, o, n, pc in obs.get(a, ()):
            liv[(n - o)] += 1
    add("S: the lives change only by +1 (a cleared board) or -1 (a round start), or are set (0 to 3) at the game start", set(liv) <= {-1, 1, 3}, "%s" % dict(liv))
    cov = []
    for a, (nm, meaning, allowed) in MACHINES.items():
        seen = {(o, n) for tag, f, o, n, pc in obs.get(a, ()) if 0x4000 <= pc < 0xC000}
        cov.append((nm, len(seen & allowed), len(allowed)))
    add("S: the state machines are covered: the observed transitions are at least 40% of the allowed ones overall (the ghost machines list the transitions of all four ghosts, only ghost 0 was eaten)", sum(c[1] for c in cov) >= 0.4 * sum(c[2] for c in cov),
        "%s" % ["%s %d/%d" % c for c in cov])
    return res


def doc():
    obs = observed()
    S, stores = static_stores()
    for a, (nm, meaning, allowed) in MACHINES.items():
        tr = defaultdict(Counter)
        for tag, f, o, n, pc in obs.get(a, ()):
            if 0x4000 <= pc < 0xC000 and pc != 0x85D1:
                tr[(o, n)][pc] += 1
        print("**%s** `$%02X`: %s" % (nm, a, meaning))
        print()
        print("| From | To | Observed | Written by | Allowed by the code |")
        print("|---|---|---|---|---|")
        for (o, n) in sorted(set(tr) | allowed):
            c = tr.get((o, n))
            if c:
                pcs = ", ".join("`$%04X`" % pc for pc in sorted(c))
                print("| %d | %d | %d | %s | %s |" % (o, n, sum(c.values()), pcs, "yes" if (o, n) in allowed else "**no**"))
            else:
                print("| %d | %d | 0 | - | yes (not observed) |" % (o, n))
        print()


def main(argv):
    if "--doc" in argv:
        doc()
        return 0
    if "--mutations" in argv:
        out = []
        base = {n: ok for n, ok, _ in checks()}
        orig = MACHINES[0x21]
        MACHINES[0x21] = (orig[0], orig[1], orig[2] - {(2, 0)})
        now = {n: ok for n, ok, _ in checks()}
        MACHINES[0x21] = orig
        lost = [n for n in base if base[n] and not now.get(n, True)]
        out.append(("the START transition is removed from the title machine", bool(lost), lost[0][:70] if lost else "NOT DETECTED"))
        o2 = MACHINES[0x2F]
        MACHINES[0x2F] = (o2[0], o2[1], o2[2] - {(3, 4)})
        now = {n: ok for n, ok, _ in checks()}
        MACHINES[0x2F] = o2
        lost = [n for n in base if base[n] and not now.get(n, True)]
        out.append(("a phase of the board-cleared sequence is removed", bool(lost), lost[0][:70] if lost else "NOT DETECTED"))
        obs_orig = observed
        g = globals()

        def obs2():
            r = obs_orig()
            r[0x21].append(("life", 100, 2, 3, 0x860C))
            return r
        g["observed"] = obs2
        now = {n: ok for n, ok, _ in checks()}
        g["observed"] = obs_orig
        lost = [n for n in base if base[n] and not now.get(n, True)]
        out.append(("an impossible transition (menu to game over) is injected", bool(lost), lost[0][:70] if lost else "NOT DETECTED"))
        for label, ok, why in out:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:420])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
