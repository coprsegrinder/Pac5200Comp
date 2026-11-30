#!/usr/bin/env python3
"""Input processing reconstruction (Stage 63): the three input paths of the game as small models, each checked against the ROM.

  1. stick  : the pot values PADDL0/1 (`$11/$12`, port 1) -> the requested direction `$8A`   (function `$7000`, first part)
  2. rules  : the requested direction and the junction mask -> the player's direction and step (`$7000`, loop at `$7153`)
  3. keys   : the translated key code in A -> the key handler `$85E5` (debounce, level, players, pause, start, reset)
  4. inventory: the hardware registers the cartridge reads (collisions, random number); nothing else

Each model is compared with the ROM routine run in the simulator on random inputs, and (stick, rules) with the live game.

Usage: python -I tools/inputproc.py [--check] [--mutations]
"""
import os
import random
import sys
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import breakpoints as B  # noqa: E402
import correlate as CO  # noqa: E402
import runtime_check as RC  # noqa: E402
import sim6502 as S  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
off = B.off
UP, DOWN, LEFT, RIGHT = 1, 2, 4, 8
OPPOSITE = (0x0C, 0x03)                     # LEFT|RIGHT and UP|DOWN


# ------------------------------------------------------------------------------------------------------ 1. the stick
def ge(a, b):
    """Unsigned compare of 8-bit values (the carry after CMP)."""
    return (a & 0xFF) >= (b & 0xFF)


def decide(px, py, prev):
    """The requested direction from the two pot values and the previous request (`$EE`).

    A pot value below `$40` (low) or at least `$A0` (high) counts as a deflection; the centre is `$72`.  One deflection
    gives its direction; two give the stronger axis, where the strength of a side is the pot value for the low side and
    `$C8 - value` for the high side (smaller = stronger).  A difference of 5 or less is a tie, and a tie goes to the
    axis other than the previous request, so a held diagonal alternates between the two directions (cornering).
    """
    ec, ed, eb, ea = px >= 0xA0, px < 0x40, py >= 0xA0, py < 0x40
    if ea:
        if ed:                                  # up + left
            if ge(py, px):
                if ge(py - 5, px):
                    return LEFT
            elif ge(px - 5, py):
                return UP
            return LEFT if prev == UP else UP
        if ec:                                  # up + right
            a = (0xC8 - py) & 0xFF
            if ge(a, px):
                if ge(a - 5, px):
                    return UP
            elif (a + 5) & 0xFF < px:
                return RIGHT
            return RIGHT if prev == UP else UP
        return UP
    if eb:
        if ed:                                  # down + left
            a = (0xC8 - px) & 0xFF
            if ge(a, py):
                if ge(a - 5, py):
                    return LEFT
            elif (a + 5) & 0xFF < py:
                return DOWN
            return LEFT if prev == DOWN else DOWN
        if ec:                                  # down + right
            if ge(py, px):
                if ge(py - 5, px):
                    return DOWN
            elif (py + 5) & 0xFF < px:
                return RIGHT
            return RIGHT if prev == DOWN else DOWN
        return DOWN
    if ec:
        return RIGHT
    if ed:
        return LEFT
    return 0


def test_stick(n=6000, seed=3):
    rng = random.Random(seed)
    bad = []
    for _ in range(n):
        pick = lambda: rng.choice([rng.randrange(256), rng.randrange(0, 0x40), rng.randrange(0xA0, 256), rng.randrange(0x40, 0xA0), rng.randrange(0xA0, 0xE5)])
        px, py, ee = pick(), pick(), rng.choice([0, 1, 2, 4, 8])
        pl = rng.choice([0, 1])                 # each player has his own controller: the pot pair of port 1 or of port 2
        res = S.run(ROM, 0x7000, {"A": 0, "X": 0, "Y": 0}, {}, {0x11 + 2 * pl: px, 0x12 + 2 * pl: py, 0xEE: ee, 0x33: pl, 0x88: 0x80}, max_steps=5000)
        got = res.writes.get(0x8A)
        if got != decide(px, py, ee):
            bad.append((px, py, ee, got))
    return n, bad


# ------------------------------------------------------------------------------------------------------ 2. the rules
def grid():
    ys = [ROM[off(0x9BC6 + i)] for i in range(10)]
    xs = [ROM[off(0x9BD0 + i)] for i in range(10)]
    tab = [ROM[off(0x9416 + i)] for i in range(154)] + [0] * 6
    return ys, xs, tab


def junction_mask(ax, ay):
    ys, xs, tab = grid()
    if ay not in ys or ax not in xs:
        return 0
    raw = tab[ys.index(ay) * 16 + xs.index(ax)]
    return raw if raw < 0x80 else raw & 0x0F


def apply_rules(req, cur, mask):
    """The player's new direction and whether it takes a step.

    Off a junction (mask 0) only a reversal is accepted and the step is always taken.  On a junction the request is
    accepted if it is non-zero, differs from the current direction and is open (request & mask); a step is taken if
    the (new) direction is open.
    """
    if mask == 0:
        if (req | cur) in OPPOSITE:
            cur = req
        return cur, True
    if req != 0 and req != cur and req & mask:
        cur = req
    return cur, bool(cur & mask)


def test_rules(n=4000, seed=5):
    rng = random.Random(seed)
    ys, xs, _ = grid()
    bad, on = [], 0
    for _ in range(n):
        if rng.random() < 0.6:
            ay, ax = rng.choice(ys), rng.choice(xs)
        else:
            ay, ax = rng.randrange(0x20, 0xD0), rng.randrange(0x20, 0xC0)
        cur, req = rng.choice([0, 1, 2, 4, 8]), rng.choice([0, 1, 2, 4, 8])
        m = junction_mask(ax, ay)
        on += m != 0
        ram = {0x67: ay, 0x6C: ax, 0x71: cur, 0x8A: req, 0xE5: 0xFF}
        res = S.run(ROM, 0x7153, {"A": 0, "X": 0, "Y": 0}, {}, ram, max_steps=3000)
        got = res.writes.get(0x71, cur)
        moved = res.writes.get(0x6C, ax) != ax or res.writes.get(0x67, ay) != ay
        want, step = apply_rules(req, cur, m)
        if got != want or (m != 0 and moved != step):
            bad.append((ax, ay, m, req, cur, got, moved, want, step))
    return n, bad, on


# ------------------------------------------------------------------------------------------------------ 3. the keys
def key_model(code, vbl, title, twop, level, pause, events):
    """The effect of one call of the key handler: (VblCount, KeyEvents, KeyCode or None, TitleState, TwoPlayerFlag, GameLevel, PauseFlag, exit)."""
    r = dict(vbl=0, events=events, key=None, title=title, twop=twop, level=level, pause=pause, exit="return")
    if vbl < 0x0A:                              # debounce: ignored unless 10 frames have passed since the last key
        return r
    r["events"], r["key"] = (events + 1) & 0xFF, code
    menu = title != 0 and title % 2 == 0        # the menu is TitleState 2 or 4
    if code == 0x0A and menu:
        r["twop"] = twop ^ 1
    elif code == 0x0B and menu:
        lv = level + 1
        if lv >= 3:
            if lv == 0x0D:
                lv = 0
            elif lv & 1:
                lv += 1
        r["level"] = lv & 0xFF
    elif code == 0x0C:
        r["title"], r["exit"] = 0, "start ($8497)"
    elif code == 0x0D and title == 0:
        r["pause"] = pause ^ 0xFF
    elif code == 0x0E:
        r["exit"] = "reset ($8391)"
    return r


def test_keys(n=3000, seed=9):
    rng = random.Random(seed)
    bad = []
    exits = {0x85CB: "return", 0x8497: "start ($8497)", 0x8391: "reset ($8391)"}
    for _ in range(n):
        code = rng.choice([0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x01, 0x05, 0x0F, 0x00])
        vbl = rng.choice([0, 3, 9, 10, 11, 40, 0x80])
        title, twop, level = rng.choice([0, 1, 2, 3, 4]), rng.choice([0, 1]), rng.choice([0, 1, 2, 3, 4, 5, 6, 8, 10, 12])
        pause, ev = rng.choice([0, 0xFF]), rng.randrange(256)
        res = S.run(ROM, 0x85E5, {"A": code, "X": 0, "Y": 0}, {}, {0x4B: vbl, 0x21: title, 0x22: twop, 0x23: level, 0x79: pause, 0xF3: ev},
                    max_steps=3000, stop_at={0x85CB, 0x8497, 0x8391})
        w = res.writes
        got = dict(vbl=w.get(0x4B, vbl), events=w.get(0xF3, ev), key=w.get(0xF1), title=w.get(0x21, title), twop=w.get(0x22, twop),
                   level=w.get(0x23, level), pause=w.get(0x79, pause), exit=exits.get(res.stopped_at))
        if got != key_model(code, vbl, title, twop, level, pause, ev):
            bad.append((code, vbl, title, got))
    return n, bad


# ------------------------------------------------------------------------------------------------------ live checks
STICKS = [(1000, 1200, 0x20, 0x72), (1200, 1400, 0xC0, 0x72), (1400, 1600, 0x72, 0x20), (1600, 1800, 0x72, 0xC0),
          (1800, 2000, 0x20, 0x72), (2000, 2200, 0x72, 0x20), (2200, 2400, 0xC0, 0x72), (2400, 2600, 0x72, 0xC0)]


def pots(f):
    for a, b, x, y in STICKS:
        if a <= f < b:
            return x, y
    return 0x72, 0x72


def live_stick():
    """Every call of `$7000` in the corr run: the request `$8A` it stores equals the model for the pots of that frame."""
    ev = CO.events("corr")
    st, n, bad = {}, 0, []
    call = None
    for e in ev:
        if e[0] == "Z":
            st[e[1]] = e[2]
            if call is not None and e[1] == 0x8A:
                call["w"] = e[2]
        elif e[0] == "E" and e[1] == 0x7000:
            call = {"frame": e[2], "ee": st.get(0xEE, 0), "w": None}
        elif e[0] == "X" and e[1] == 0x7000 and call is not None:
            f = call["frame"]
            if not any(f in (a, a + 1, b, b + 1) for a, b, x, y in STICKS) and call["w"] is not None:
                n += 1
                px, py = pots(f)
                if call["w"] != decide(px, py, call["ee"]):
                    bad.append((f, px, py, call["ee"], call["w"]))
            call = None
    return n, bad


def live_direction():
    """In the live game ActorDir[4] (`$71`) changes only to the request `$8A` stored last."""
    n, bad = 0, []
    for tag in ("corr", "life", "twop", "lvl"):
        if not os.path.exists(os.path.join(ROOT, "analysis", "step29", tag, "log.txt")):
            continue
        req, cur = 0, 0
        for e in CO.events(tag):
            if e[0] != "Z":
                continue
            if e[1] == 0x8A:
                req = e[2]
            elif e[1] == 0x71 and e[3] == 0x7168 or e[1] == 0x71 and e[3] in (0x718B, 0x7166, 0x7189):
                n += 1
                if e[2] != req:
                    bad.append((tag, e[4], e[2], req))
    return n, bad


def inventory():
    """Hardware registers read by cartridge code, from the decoded instructions."""
    R = RC.static()["R"]
    reads = Counter()
    for i in R["ins"]:
        if i["op"] in RC.A.__dict__.get("READ_OPS", ()) or i["op"] in ("LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "ADC", "SBC", "AND", "ORA", "EOR", "BIT"):
            if i["arg"] is not None and i["mode"] in (6, 7, 8) and i["arg"] >= 0xC000:
                reads[i["arg"]] += 1
    return reads


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    n, bad = test_stick()
    add("I: the stick model (dominant axis, hysteresis 5, alternation on a tie) equals the ROM routine `$7000` on random pot values including the out-of-range ones, for both players (pot pairs `$11/$12` and `$13/$14`)", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:3]))
    n, bad, on = test_rules()
    add("I: the direction rules (reversal anywhere, turns only on junctions, step only if open) equal the ROM loop `$7153`", not bad, "%d cases (%d on a junction), %d differ %s" % (n, on, len(bad), bad[:2]))
    n, bad = test_keys()
    add("I: the key handler model (debounce 10, menu states 2 and 4, level steps, pause, start, reset) equals the ROM handler `$85E5`", not bad, "%d cases, %d differ %s" % (n, len(bad), bad[:2]))
    if os.path.exists(os.path.join(ROOT, "analysis", "step29", "corr", "log.txt")):
        n, bad = live_stick()
        add("I: in the live game every request `$8A` equals the stick model for the pots of that frame", n > 800 and not bad, "%d calls compared, %d differ %s" % (n, len(bad), bad[:2]))
        n, bad = live_direction()
        add("I: in the live game the player's direction changes only to the request stored last", n >= 5 and not bad, "%d changes, %d to another value %s" % (n, len(bad), bad[:2]))
    inv = inventory()
    names = {0xC002: "M2PF", 0xC009: "M1PL", 0xC00A: "M2PL", 0xE80A: "RANDOM"}
    add("I: the cartridge reads only four hardware registers (the collision registers M2PF, M1PL, M2PL and RANDOM); no TRIG, CONSOL, POT or KBCODE", set(inv) == set(names), "%s" % {names.get(k, hex(k)): v for k, v in sorted(inv.items())})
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
        rom = bytearray(ROM)
        rom[off(0x709D) + 1] ^= 0x10                    # the constant $C8 of the mirrored axis strength
        ROM = bytes(rom)
        lost("the constant of the mirrored axis strength is changed", "stick model")
        ROM = saved
        rom = bytearray(ROM)
        rom[off(0x715E) + 1] ^= 0x01                    # CMP #$0C: the reversal test
        ROM = bytes(rom)
        lost("the reversal test of the direction rules is changed", "direction rules")
        ROM = saved
        rom = bytearray(ROM)
        rom[off(0x85EB) + 1] ^= 0x02                    # CPX #$0A: the debounce count
        ROM = bytes(rom)
        lost("the debounce count of the key handler is changed", "key handler model")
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
