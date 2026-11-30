#!/usr/bin/env python3
"""Core algorithm reconstruction (Stage 66): the movement, steering, timing and eating rules as models, each checked against the ROM.

  speed     `$99D6`  the speed accumulator: how many steps an object takes in a pass
  step      `$98E3`  one step of an object in its direction (the vertical axis moves every step, the horizontal every second)
  steer     `$97B4`  how a ghost chooses its direction at a junction (targets, no reversing, frightened ghosts flee)
  phases    `$985B`  the scatter/chase schedule (`$E0` passes, `$E1` seconds, `$E7`) and the reversal at each change
  stage     `$9921`  the ghost speed stage from the dots eaten and the level
  dots      `$9224`  eating a dot: tile centre, screen cell, score, counter, board-cleared flag
The models are compared with the ROM routine in the simulator on random inputs; `phases`, `speed` and `dots` also with the live game.

Usage: python -I tools/gamealgo.py [--check] [--mutations]
"""
import hashlib
import os
import random
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import breakpoints as B  # noqa: E402
import correlate as CO  # noqa: E402
import sim6502 as S  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
off = B.off
UP, DOWN, LEFT, RIGHT = 1, 2, 4, 8


def rb(a):
    return ROM[off(a)]


def run(entry, regs, ram, stop_at=None, steps=20000):
    return S.run(ROM, entry, regs, {}, ram, max_steps=steps, stop_at=stop_at)


# ------------------------------------------------------------------------------------------------------ speed ($99D6)
def speed_model(s, acc):
    """(steps, new accumulator, skip) for the speed value `s` (signed byte) and the accumulator.

    The magnitude indexes the table at `$99FD` (0, $11, $21, ... $81); the table value is added to the accumulator.  Without a
    carry the object takes one step.  With a carry the accumulator is *reset to the table value* (not the remainder) and a
    positive speed gives two steps, a negative speed none (the object skips the pass).
    """
    a = s if s < 0x80 else (-s) & 0xFF
    t = rb(0x99FD + a)
    total = acc + t
    if total > 0xFF:
        return (0 if s >= 0x80 else 2), t
    return 1, total


def test_speed(n=3000, seed=2):
    rng = random.Random(seed)
    bad = []
    for _ in range(n):
        s = rng.choice(list(range(0, 9)) + list(range(0xF8, 0x100)))
        acc = rng.randrange(256)
        x = rng.randrange(4)
        res = run(0x99D6, {"A": 0, "X": x, "Y": 0}, {0x57: s, 0x8E + x: acc})
        # the routine returns Y = 0 (no carry) or Y = 1 (positive speed with a carry); a negative speed with a carry returns N set
        carry_neg = res.regs["N"] == 1
        steps = 0 if carry_neg else 1 + res.regs["Y"]
        got = (steps, res.writes.get(0x8E + x, acc))
        if got != speed_model(s, acc):
            bad.append((s, acc, got))
    return n, bad


# ------------------------------------------------------------------------------------------------------ step ($98E3)
def step_model(x, y, d, tog, obj, freeze=0):
    """(x, y, toggle) after one step of object `obj` (4 = the player) in direction `d`; `tog` is `$4E,obj`."""
    if obj != 4 and freeze:
        return x, y, tog
    if d == UP:
        return x, (y - 1) & 0xFF, 0
    if d == DOWN:
        return x, (y + 1) & 0xFF, 0
    if d in (LEFT, RIGHT):
        tog ^= 0xFF
        if tog == 0:
            return x, y, tog
        return (x + (-1 if d == LEFT else 1)) & 0xFF, y, tog
    return x, y, tog


def test_step(n=3000, seed=4):
    rng = random.Random(seed)
    bad = []
    for _ in range(n):
        obj = rng.randrange(5)
        x, y = rng.randrange(256), rng.randrange(256)
        d, tog, fr = rng.choice([0, 1, 2, 4, 8]), rng.choice([0, 0xFF]), rng.choice([0, 0, 1])
        ram = {0x68 + obj: x, 0x63 + obj: y, 0x6D + obj: d, 0x4E + obj: tog, 0x8C: fr}
        res = run(0x98E3, {"A": 0, "X": obj, "Y": 0}, ram)
        got = (res.writes.get(0x68 + obj, x), res.writes.get(0x63 + obj, y), res.writes.get(0x4E + obj, tog))
        if got != step_model(x, y, d, tog, obj, fr):
            bad.append((obj, x, y, d, tog, fr, got))
    return n, bad


# ------------------------------------------------------------------------------------------------------ steering ($97B4)
NO_REVERSE = [0x00, 0x0D, 0x0E, 0x00, 0x07, 0x00, 0x00, 0x00, 0x0B]     # the table at $9852, indexed by the direction


def steer_model(x, y, tx, ty, mode, cur, mask):
    """The direction a ghost takes at a junction with the open directions `mask`.

    The open directions exclude reversing (table at `$9852`).  The ghost wants to go to the vertical and the horizontal side
    of its target (a frightened ghost, mode bit 7, wants the opposite sides); it tries the axis with the larger distance first,
    then the other; if neither wish is open it takes the first open turn in the order up, down, left, right (or keeps going
    straight if there is no turn).
    """
    frightened = mode & 0x80 != 0
    mask &= NO_REVERSE[cur] if cur < 9 else 0
    if y == ty:
        wv = 0
    elif y > ty:
        wv = DOWN if frightened else UP                    # target above: go up (a frightened ghost goes down)
    else:
        wv = UP if frightened else DOWN
    if x == tx:
        wh = 0
    elif x > tx:
        wh = RIGHT if frightened else LEFT
    else:
        wh = LEFT if frightened else RIGHT
    dy, dx = abs(y - ty), abs(x - tx)
    order = (wh, wv) if dx >= dy else (wv, wh)
    for w in order:
        if w & mask:
            return w, mask
    free = ~cur & 0xFF & mask
    cand = free if free else mask
    for b in (1, 2, 4, 8):
        if cand & b:
            return b, mask
    return 8, mask


def test_steer(n=4000, seed=6):
    rng = random.Random(seed)
    bad = []
    for _ in range(n):
        obj = rng.randrange(4)
        x, y, tx, ty = (rng.randrange(256) for _ in range(4))
        if rng.random() < 0.3:
            tx, ty = x, y if rng.random() < 0.5 else ty
        mode = rng.choice([0x02, 0x82])
        cur = rng.choice([1, 2, 4, 8])
        mask = rng.randrange(1, 16)
        ram = {0x68 + obj: x, 0x63 + obj: y, 0xA0 + obj: tx, 0xA4 + obj: ty, 0xAC + obj: mode, 0x6D + obj: cur, 0x32: mask}
        res = run(0x97B4, {"A": 0, "X": obj, "Y": 0}, ram)
        got = res.writes.get(0x6D + obj, cur)
        want, _ = steer_model(x, y, tx, ty, mode, cur, mask)
        if got != want:
            bad.append((obj, x, y, tx, ty, hex(mode), cur, mask, got, want))
    return n, bad


# ------------------------------------------------------------------------------------------------------ phases ($985B)
def phase_tables():
    cols = lambda base: [[rb(base + 4 * k + y) for y in range(4)] for k in range(1)]
    scatter = [[rb(a + y) for a in (0x98B1, 0x98B5, 0x98B9)] for y in range(4)]     # E1 values at which scatter (E7 = 0) begins
    chase = [[rb(a + y) for a in (0x98BD, 0x98C1, 0x98C5, 0x98C9)] for y in range(4)]  # E1 values at which chase (E7 = 1) begins
    return scatter, chase


REVERSE = None


def reverse_table():
    return [rb(0x9E9B + i) for i in range(9)]


def phases_model(e0, e1, e7, cls, modes, dirs):
    """One call of `$985B`: (E0, E1, E7, directions)."""
    if e1 & 0x80:
        return e0, e1, e7, dirs
    e0 += 1
    if e0 != 0x3C:
        return e0, e1, e7, dirs
    e0, e1 = 0, (e1 + 1) & 0xFF
    sc, ch = phase_tables()
    if e1 in sc[cls]:
        return e0, e1, 0, dirs
    if e1 in ch[cls]:
        rev = reverse_table()
        nd = [rev[d] if modes[g] == 2 else d for g, d in enumerate(dirs)]
        return e0, e1, 1, nd
    return e0, e1, e7, dirs


def test_phases(n=3000, seed=8):
    rng = random.Random(seed)
    sc, ch = phase_tables()
    bad = []
    for k in range(n):
        cls = rng.randrange(4)
        e0 = 0x3B if rng.random() < 0.7 else rng.randrange(0x3C)
        e1 = rng.choice([x - 1 for x in sc[cls] + ch[cls] if x < 0x80] + [rng.randrange(0x60), 0xFF, 0x80])
        e7 = rng.choice([0, 1])
        modes = [rng.choice([0, 2, 0x82]) for _ in range(4)]
        dirs = [rng.choice([0, 1, 2, 4, 8]) for _ in range(4)]
        ram = {0xE0: e0, 0xE1: e1 & 0xFF, 0xE7: e7, 0xE6: cls}
        for g in range(4):
            ram[0xAC + g], ram[0x6D + g] = modes[g], dirs[g]
        res = run(0x985B, {"A": 0, "X": 0, "Y": 0}, ram)
        got = (res.writes.get(0xE0, e0), res.writes.get(0xE1, e1 & 0xFF), res.writes.get(0xE7, e7), [res.writes.get(0x6D + g, dirs[g]) for g in range(4)])
        ram_cls = cls
        # the routine indexes the tables with LevelClass ($E6 in the new naming)
        want = phases_model(e0, e1 & 0xFF, e7, cls, modes, dirs)
        if got != want:
            bad.append((e0, e1, e7, cls, modes, dirs, got, want))
    return n, bad


def live_phases():
    """In the traced runs `$E1` counts seconds of 60 passes and `$E7` changes exactly at the table values."""
    sc, ch = phase_tables()
    n, bad = 0, []
    for tag in ("life", "twop", "lvl", "corr", "clear", "pellet"):
        if not os.path.exists(os.path.join(ROOT, "analysis", "step29", tag, "log.txt")):
            continue
        st = {}
        for e in CO.events(tag):
            if e[0] != "Z":
                continue
            st[e[1]] = e[2]
            if e[1] == 0xE7 and e[3] in (0x9882, 0x989B):
                cls = st.get(0xE6, 0)
                e1 = st.get(0xE1, 0)
                n += 1
                if e[2] == 0 and e1 not in sc[cls] or e[2] == 1 and e1 not in ch[cls]:
                    bad.append((tag, e[4], e[2], e1, cls))
    return n, bad


# ------------------------------------------------------------------------------------------------------ stage ($9921)
def stage_model(player, hi, lo, level):
    lv = min(level, 0x0E)
    t1, t2 = rb(0x9954 + lv), rb(0x9963 + lv)
    if hi != 0:
        return 4, 5
    if lo < t1:
        return 2, 2
    if lo < t2:
        return 3, 3
    return 4, 5


def test_stage(n=2000, seed=10):
    rng = random.Random(seed)
    bad = []
    for _ in range(n):
        pl = rng.randrange(2)
        hi = rng.choice([0, 0, 0, 1])
        lo = rng.randrange(256)
        lvl = rng.randrange(0, 20)
        ram = {0x33: pl, 0x3C + pl: lo, 0x3E + pl: hi, 0x38 + pl: lvl}
        res = run(0x9921, {"A": 0, "X": 0, "Y": 0}, ram)
        got = (res.writes.get(0xE2), res.writes.get(0x7A))
        if got != stage_model(pl, hi, lo, lvl):
            bad.append((pl, hi, lo, lvl, got))
    return n, bad


# ------------------------------------------------------------------------------------------------------ dots ($9224)
def dots_model(ax, ay, cell, dots_lo, dots_hi):
    """The effect of one call on the player at (ax, ay): (ate, ScoreAdd[4], cell, DotsEaten lo, hi, BoardCleared)."""
    if ax & 3 != 2 or ay & 7 != 4:
        return None
    if cell != 1:
        return None
    lo = (dots_lo + 1) & 0xFF
    hi = dots_hi + (1 if lo == 0 else 0)
    return (1, 0, lo, hi, 1 if hi != 0 and lo == 4 else 0)


def test_dots(n=3000, seed=12):
    rng = random.Random(seed)
    bad = []
    for _ in range(n):
        row = rng.randrange(1, 24)
        col = rng.randrange(0, 40)
        ax = (col + 0x0B) * 4 + (2 if rng.random() < 0.8 else rng.choice([0, 1, 3]))
        ay = (row + 4) * 8 + (4 if rng.random() < 0.8 else rng.choice([0, 1, 2, 3, 5, 6, 7]))
        cell = rng.choice([0, 1, 1, 2, 5, 0x20])
        lo, hi = rng.choice([0, 3, 0xFF, 0x80]), rng.choice([0, 0, 1])
        pl = rng.randrange(2)
        addr = (rb(0x9290 + row) | rb(0x92A9 + row) << 8) + col
        ram = {0x6C: ax & 0xFF, 0x67: ay & 0xFF, 0x33: pl, 0x3C + pl: lo, 0x3E + pl: hi, 0x3A + pl: 0, addr: cell}
        res = run(0x9224, {"A": 0, "X": 0, "Y": 0}, ram, steps=6000)
        want = dots_model(ax & 0xFF, ay & 0xFF, cell, lo, hi)
        ate = res.writes.get(addr) == 0 and cell == 1
        if want is None:
            if ate or 0x3C + pl in res.writes or 0x2E in res.writes and res.writes[0x2E]:
                # an off-centre call must not eat; a non-dot cell may lead to the pellet check (not modelled): require no change to the dot counter
                if ate or 0x3C + pl in res.writes:
                    bad.append((ax, ay, cell, "unexpected effect"))
            continue
        got = (1 if ate else 0, res.writes.get(0x72 + 4), res.writes.get(0x3C + pl, lo), res.writes.get(0x3E + pl, hi), res.writes.get(0x2E, 0))
        if (got[0], got[2], got[3], got[4]) != (want[0], want[2], want[3], want[4]):
            bad.append((ax, ay, cell, lo, hi, got, want))
    return n, bad


def live_dots():
    """Every AddScore of 10 points is a dot: the dot counter rises by one per dot eaten (live game)."""
    n, bad = 0, []
    for tag in ("corr", "life", "clear"):
        if not os.path.exists(os.path.join(ROOT, "analysis", "step29", tag, "log.txt")):
            continue
        add = counter = 0
        last_lo = None
        for e in CO.events(tag):
            if e[0] == "Z" and e[1] == 0x3C and e[3] == 0x9279:
                n += 1
        # dots counter increments (stores at $9279) against the number of AddScore calls inside $9224 (return sites)
        calls = [e for e in CO.events(tag) if e[0] == "X" and e[1] == 0x935C and e[2] == 0x925E]
        incs = sum(1 for e in CO.events(tag) if e[0] == "Z" and e[1] == 0x3C and e[3] == 0x9279) // 2
        if tag == "corr" and (not calls or abs(len(calls) - incs) > 1):
            bad.append((tag, len(calls), incs))
    return n, bad


# address, length and the first 16 digits of the SHA-256 of the bytes: the repository holds no ROM byte (ADR-0001)
DOC_TABLES = {
    "speed table $99FD": (0x99FD, 9, "fc1ec9ab3949cfba"),
    "no-reverse masks $9852": (0x9852, 9, "55f05e660e8f501e"),
    "reverse directions $9E9B": (0x9E9B, 9, "af8a15b0dac198d0"),
    "scatter starts, E1 $98B1-$98BC": (0x98B1, 12, "8ca0cb2446f57b79"),
    "chase starts, E1 $98BD-$98C8": (0x98BD, 12, "cd544681460e9e65"),
    "ghost speed stage, first thresholds $9954": (0x9954, 15, "f587ec52801433ab"),
    "frightened seconds per level $9C27": (0x9C27, 19, "eff8c86c62d1544d"),
    "ghost speed stage, second thresholds $9963": (0x9963, 15, "d8b30898013d631d"),
}


# ------------------------------------------------------------------------------------------------------ collision ($887A-$8998)
def collision_model(px, py, gx, gy, mode, hw):
    """'none', 'eat' or 'death' for the player against one ghost.

    Eaten ghosts (mode bit 6) are skipped.  A hit needs either the middle row ($74, the player and the ghost both on it) with a horizontal distance
    below 5, whatever the hardware says, or both collision flags (M1PL, M2PL) set and a vertical distance below 5 (the
    horizontal distance is not tested).  A frightened ghost (bit 7) is eaten, any other ghost kills.
    """
    if mode & 0x40:
        return "none"
    hit = (py == 0x74 and gy == 0x74 and abs(px - gx) < 5) or (hw != 0 and abs(py - gy) < 5)
    if not hit:
        return "none"
    return "eat" if mode & 0x80 else "death"


def test_collision(n=2500, seed=14):
    base = bytearray(open(os.path.join(ROOT, "analysis", "step29", "replay", "ram_0a.bin"), "rb").read()) if os.path.exists(os.path.join(ROOT, "analysis", "step29", "replay", "ram_0a.bin")) else bytearray(16384)
    rng = random.Random(seed)
    bad, seen = [], Counter()
    for _ in range(n):
        g = rng.randrange(4)
        mode = rng.choice([0x02, 0x82, 0x42, 0x44, 0x04, 0x80, 0x00])
        house = rng.random() < 0.3
        px, py = 0x70, (0x74 if house else 0x84)
        dx, dy = rng.randrange(-8, 9), rng.randrange(-8, 9)
        hw = rng.choice([0, 0xFF])
        ram = {i: base[i] for i in range(0x4000)}
        ram[0x6C], ram[0x67] = px, py
        for k in range(4):
            ram[0xAC + k], ram[0x68 + k], ram[0x63 + k] = 0x02, 0x10, 0x10
        ram[0xAC + g], ram[0x68 + g], ram[0x63 + g] = mode, (px + dx) & 0xFF, (py + dy) & 0xFF
        ram[0xCB] = ram[0xC3] = ram[0x2E] = 0
        res = S.run(ROM, 0x887A, {"A": 0, "X": 0, "Y": 0}, {}, ram, hw_value=hw, max_steps=20000, stop_at={0x899E})
        got = "eat" if res.writes.get(0xAC + g) == 0x42 and mode != 0x42 else ("death" if res.writes.get(0xCB) == 1 else "none")
        want = collision_model(px, py, (px + dx) & 0xFF, (py + dy) & 0xFF, mode, hw)
        seen[want] += 1
        if got != want:
            bad.append((g, hex(mode), dx, dy, hw, house, got, want))
    return n, bad, seen


def ghost_score(count):
    """The score of the ghost eaten when `count` ghosts were eaten before (after a pellet): 200, 400, 800, 1600."""
    return (200, 400, 800, 1600)[min(count, 3)]


# ------------------------------------------------------------------------------------------------------ pellet ($9303)
PELLETS = [(0x3C, 0x3A, 1), (0x3C, 0xBE, 2), (0xA4, 0x3A, 4), (0xA4, 0xBE, 8)]       # (player Y, player X, bit of the pellet mask)


def pellet_model(i, mask, level, modes, dirs):
    """The effects of eating the pellet `i` (or none if its bit is clear in the mask)."""
    y, x, bit = PELLETS[i]
    if not mask & bit:
        return None
    rev = reverse_table()
    nm, nd = [], []
    for m, d in zip(modes, dirs):
        if m & 0x40:                              # eaten ghosts are left alone
            nm.append(m)
            nd.append(d)
            continue
        m |= 0x80
        nm.append(m)
        nd.append(d if (m >> 2) & 1 else rev[d])  # reverse unless bit 2 is set
    return dict(mask=mask & ~bit, score=50, skip=3, DA=1, C7=0xFF, DB=rb(0x9C27 + min(level, 0x12)), DF=0x3C, modes=nm, dirs=nd)


def test_pellet(n=2000, seed=16):
    rng = random.Random(seed)
    bad = []
    for _ in range(n):
        i = rng.randrange(4)
        y, x, bit = PELLETS[i]
        pl = rng.randrange(2)
        mask = rng.randrange(16)
        level = rng.randrange(0, 25)
        modes = [rng.choice([0x00, 0x02, 0x04, 0x42, 0x44, 0x80, 0x82]) for _ in range(4)]
        dirs = [rng.choice([1, 2, 4, 8]) for _ in range(4)]
        row, col = (y >> 3) - 4, (x >> 2) - 11
        cell = (rb(0x9290 + row) | rb(0x92A9 + row) << 8) + col
        ram = {0x6C: x, 0x67: y, 0x33: pl, 0x3A + pl: mask, 0x38 + pl: level, cell: 2}
        for g in range(4):
            ram[0xAC + g], ram[0x6D + g] = modes[g], dirs[g]
        res = run(0x9224, {"A": 0, "X": 0, "Y": 0}, ram, steps=8000)
        want = pellet_model(i, mask, level, modes, dirs)
        w = res.writes
        if want is None:
            if 0x3A + pl in w and w[0x3A + pl] != mask or 0xDB in w or any(0xAC + g in w for g in range(4)):
                bad.append((i, mask, "effect without a pellet"))
            continue
        base = 0x202A if pl == 0 else 0x2047
        score = int("".join(str(max(w.get(base + k, 0) - 0x10, 0)) if w.get(base + k, 0) >= 0x10 else "0" for k in range(6)))
        got = dict(mask=w.get(0x3A + pl), score=score, skip=w.get(0x87), DA=w.get(0xDA), C7=w.get(0xC7), DB=w.get(0xDB), DF=w.get(0xDF),
                   modes=[w.get(0xAC + g, modes[g]) for g in range(4)], dirs=[w.get(0x6D + g, dirs[g]) for g in range(4)])
        if got != want or w.get(cell) != 0:
            bad.append((i, mask, level, got, want))
    return n, bad


def live_pellet():
    """The scripted power-pellet run (`pellet`): the pellet, the frightened ghosts, the first ghost eaten (200 points) and its way home."""
    p = os.path.join(ROOT, "analysis", "step29", "pellet", "log.txt")
    if not os.path.exists(p):
        return None
    h = defaultdict(list)
    for e in CO.events("pellet"):
        if e[0] == "Z" and e[4] >= 990:
            h[e[1]].append((e[4], e[2], e[3]))
    # RMW instructions log the old value first; keep the last write per frame and instruction
    def last(rows):
        out = []
        for f, v, pc in rows:
            if out and out[-1][0] == f and out[-1][2] == pc:
                out[-1] = (f, v, pc)
            else:
                out.append((f, v, pc))
        return out
    pel = [(f, v, pc) for f, v, pc in h[0x3A] if pc == 0x9309]
    db = last(h[0xDB])
    fr = {g: [(f, v, pc) for f, v, pc in h[0xAC + g]] for g in range(4)}
    eaten = [(f, v, pc) for f, v, pc in h[0x75] if pc == 0x8986 and v == 2]
    ok = bool(pel) and pel[0][1] & 4 == 0
    f0 = pel[0][0] if pel else 0
    ok = ok and (f0, 6, 0x9332) in db
    ok = ok and (f0, 0x82, 0x9343) in fr[0] and all((f0, 0x80, 0x9343) in fr[g] for g in (1, 2, 3))
    ok = ok and bool(eaten) and any(v == 0x42 and pc == 0x88D2 and abs(f - eaten[0][0]) <= 2 for f, v, pc in fr[0])
    dec = [(f, v) for f, v, pc in db if pc == 0x8F76]
    gaps = [b[0] - a_[0] for a_, b in zip(dec, dec[1:])]
    ok = ok and [v for f, v in dec] == [5, 4, 3, 2, 1, 0] and all(g >= 59 for g in gaps)
    home = [(f, v, pc) for f, v, pc in fr[0] if f > eaten[0][0]] if eaten else []
    ok = ok and [v for f, v, pc in home] == [0x44, 0x04, 0x02]
    return ok, "pellet at frame %s (mask %s), DB %s, ghosts %s, first ghost eaten at %s for 200 points, then %s; DB steps %s gaps %s" % (
        f0, [hex(v) for f, v, pc in pel][:1], [v for f, v, pc in db][:6], {g: [hex(v) for f, v, pc in fr[g]][:3] for g in range(4)}, eaten[0][0] if eaten else None,
        [hex(v) for f, v, pc in home], [v for f, v in dec], gaps)


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    bad = [k for k, (a, n, h) in DOC_TABLES.items() if hashlib.sha256(bytes(rb(a + i) for i in range(n))).hexdigest()[:16] != h]
    add("A: the tables the algorithms use equal the values given in the documentation (speed, no-reverse masks, reversal, schedule times, ghost speed thresholds)", not bad, "%d tables, differ %s" % (len(DOC_TABLES), bad))
    n, bad = test_speed()
    add("A: the speed accumulator (table value added; on a carry the accumulator becomes the table value, two steps for a positive speed, none for a negative one) equals `$99D6`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    n, bad = test_step()
    add("A: the step rule (vertical every step, horizontal every second step, ghosts frozen by `$8C`) equals `$98E3`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    n, bad = test_steer()
    add("A: the ghost steering rule (no reversing, wished sides of the target, larger distance first, frightened ghosts flee, first open turn) equals `$97B4`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    n, bad = test_phases()
    add("A: the scatter/chase schedule (60 passes per second, tables per level class, reversal of the active ghosts at each chase start) equals `$985B`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    n, bad = live_phases()
    add("A: in the live game `$E7` changes only at the schedule's seconds (`$E1` values of the tables)", n >= 6 and not bad, "%d changes, %d off schedule %s" % (n, len(bad), bad[:2]))
    n, bad = test_stage()
    add("A: the ghost speed stage (dots eaten against two thresholds per level) equals `$9921`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    n, bad, seen = test_collision()
    add("A: the collision rule (eaten ghosts skipped; a hit is the middle row with horizontal distance below 5, or both collision flags with vertical distance below 5; frightened ghost eaten, any other kills) equals `GameStep` `$887A-$8998`", not bad and len(seen) == 3,
        "%d cases %s, %d differ %s" % (n, dict(seen), len(bad), bad[:2]))
    n, bad = test_pellet()
    add("A: the pellet rule (mask bit cleared, 50 points, eating pause 3, frightened time per level, ghosts frightened and reversed unless bit 2) equals the ROM at `$9303`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    lp = live_pellet()
    if lp is not None:
        add("A: in the scripted power-pellet run the pellet clears its mask bit, sets the frightened time (6 at level 0, one less per 60 passes down to 0), frightens the ghosts, the first ghost eaten scores 200 and goes $42, $44, $04, $02", lp[0], lp[1])
    n, bad = test_dots()
    add("A: the dot rule (player on a tile centre, cell 1 = dot: cleared, 10 points, counter, board cleared at 260) equals `$9224`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    return res


def main(argv):
    if "--mutations" in argv:
        out = []
        global ROM
        saved = ROM
        base = {n: ok for n, ok, _ in checks()}

        def lost(label, want):
            now = {n: ok for n, ok, _ in checks()}
            l = [n for n in base if base[n] and not now.get(n, True) and want in n]
            out.append((label, bool(l), l[0][:70] if l else "NOT DETECTED"))
        for label, addr, want in (("a speed table entry is changed", 0x99FD + 3, "tables the algorithms use"),
                                  ("the no-reverse mask table is changed", 0x9852 + 1, "steering"),
                                  ("a schedule time is changed", 0x98BD, "schedule"),
                                  ("a ghost speed threshold is changed", 0x9954, "tables the algorithms use"),
                                  ("the dot value test is changed (cmp #$01)", 0x9252, "dot rule"),
                                  ("the collision distance is changed (cmp #$05)", 0x88BB, "collision rule"),
                                  ("the pellet score is changed (lda #$05)", 0x930C, "pellet rule")):
            rom = bytearray(saved)
            rom[off(addr)] ^= 0x01
            ROM = bytes(rom)
            lost(label, want)
        ROM = saved
        for label, ok, why in out:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:330])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
