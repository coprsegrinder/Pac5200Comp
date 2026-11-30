#!/usr/bin/env python3
"""Oracle vectors for the C++ core (Stages 75-76): the ROM's own routines run in the simulator on random inputs.

Each vector is one line of a local text file (analysis/step39/vectors.txt; derived from the ROM, never committed):

    name ; cmp ; A,X,Y in ; pokes (addr:value ...) ; A,X,Y,N,Z out ; writes (addr:value ...) ; stopped-at

The C++ test builds a RAM image from zeros plus the pokes, calls its translation of the routine, and requires the registers named in
`cmp` and the **whole RAM image** (pokes overlaid with the routine's writes) to be equal.  The routines and what they are:

  speed_step $99D6, speed_accumulate $99E2, step_object $98E3, junction_directions $93CF, steer_ghost $97B4,
  update_ghost_stage $9921, add_score $935C (stopped where it would jump to $8D36).

Also writes `tables.txt` (start address, size, hex bytes) for every table of analysis/db/tables.csv: the independent source of the
addresses used by `include/pm/tables.hpp`.

Usage: python -I tools/oracle_vectors.py [--write] [--count N] [--seed S]     (without --write: print the numbers only)
"""
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sim6502 as S  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
OUT = os.path.join(ROOT, "analysis", "step39")


def rb(a):
    return ROM[a - 0x6000]


def fmt(d):
    return " ".join("%04X:%02X" % (a, v) for a, v in sorted(d.items()))


def run_case(name, cmp, entry, regs, pokes, stop_at=None):
    res = S.run(ROM, entry, regs, {}, dict(pokes), max_steps=20000, stop_at=stop_at)
    out = res.regs
    stopped = res.stopped_at if res.stopped_at is not None else 0
    return "%s;%s;%02X,%02X,%02X;%s;%02X,%02X,%02X,%d,%d;%s;%04X" % (
        name, cmp, regs["A"], regs["X"], regs["Y"], fmt(pokes), out["A"], out["X"], out["Y"], out["N"], out["Z"], fmt(res.writes), stopped)


def speed_step(rng):
    x = rng.randrange(5)
    yi = rng.randrange(7)
    speed = rng.choice(list(range(0, 9)) * 2 + list(range(0xF8, 0x100)) * 2 + [rng.randrange(256)])
    pokes = {0x57 + i: rng.choice([0, 1, 2, 3, 0xFE, 0xFF, rng.randrange(256)]) for i in range(7)}
    pokes[0x57 + yi] = speed
    pokes[0x8E + x] = rng.randrange(256)
    return run_case("speed_step", "Y,N", 0x99D6, {"A": rng.randrange(256), "X": x, "Y": yi}, pokes)


def speed_accumulate(rng):
    x = rng.randrange(5)
    mag = rng.choice(list(range(0, 9)) * 2 + [rng.randrange(256)])
    pokes = {0xE4: rng.choice([0, 0x80, rng.randrange(256)]), 0x8E + x: rng.randrange(256)}
    return run_case("speed_accumulate", "Y,N", 0x99E2, {"A": mag, "X": x, "Y": rng.randrange(256)}, pokes)


def step_object(rng):
    obj = rng.randrange(5)
    pokes = {0x68 + obj: rng.randrange(256), 0x63 + obj: rng.randrange(256), 0x6D + obj: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)]),
             0x4E + obj: rng.choice([0, 0xFF, rng.randrange(256)]), 0x8C: rng.choice([0, 0, 1, rng.randrange(256)])}
    return run_case("step_object", "", 0x98E3, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)


def junction_directions(rng):
    obj = rng.randrange(5)
    gy = [rb(0x9BC6 + i) for i in range(10)]
    gx = [rb(0x9BD0 + i) for i in range(10)]
    y = rng.choice(gy) if rng.random() < 0.8 else rng.randrange(256)
    x = rng.choice(gx) if rng.random() < 0.8 else rng.randrange(256)
    pokes = {0x63 + obj: y, 0x68 + obj: x, 0xAC + (obj & 3): rng.choice([0x02, 0x82, 0x00, 0x01, rng.randrange(256)]), 0x32: rng.randrange(256)}
    return run_case("junction_directions", "A,Z", 0x93CF, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)


def steer_ghost(rng):
    obj = rng.randrange(4)
    x, y, tx, ty = (rng.randrange(256) for _ in range(4))
    r = rng.random()
    if r < 0.25:
        tx = x
    elif r < 0.5:
        ty = y
    elif r < 0.6:
        tx, ty = x, y
    elif r < 0.75:
        tx, ty = (x + rng.randrange(-3, 4)) & 0xFF, (y + rng.randrange(-3, 4)) & 0xFF
    pokes = {0x68 + obj: x, 0x63 + obj: y, 0xA0 + obj: tx, 0xA4 + obj: ty, 0xAC + obj: rng.choice([0x02, 0x82, 0x00, 0x80, rng.randrange(256)]),
             0x6D + obj: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)]), 0x32: rng.choice([rng.randrange(16), rng.randrange(256)]),
             0xB4 + obj: rng.randrange(256), 0xB8 + obj: rng.randrange(256), 0xE4: rng.randrange(256)}
    return run_case("steer_ghost", "A", 0x97B4, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)


def update_ghost_stage(rng):
    p = rng.choice([0, 1, 0, 1, rng.randrange(4)])
    pokes = {0x33: p, 0x3C + p: rng.randrange(256), 0x3E + p: rng.choice([0, 0, 0, 1, rng.randrange(256)]),
             0x38 + p: rng.choice(list(range(0, 21)) + [rng.randrange(256)]), 0xE2: rng.randrange(256), 0x7A: rng.randrange(256)}
    # dots eaten near the thresholds of the level
    lv = min(pokes[0x38 + p], 0x0E)
    if rng.random() < 0.6 and pokes[0x3E + p] == 0:
        pokes[0x3C + p] = (rb(0x9954 + lv) + rng.choice([-1, 0, 1]) if rng.random() < 0.5 else rb(0x9963 + lv) + rng.choice([-1, 0, 1])) & 0xFF
    return run_case("update_ghost_stage", "", 0x9921, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def add_score(rng):
    player = rng.choice([0, 1])
    base = 0x2000 + (0x2A if player == 0 else 0x47)
    pokes = {0x33: player, 0x78: rng.randrange(256), 0x34 + player: rng.randrange(4), 0x36 + player: rng.choice([0, 0, 1])}
    if rng.random() < 0.7:
        v = rng.choice([rng.randrange(1000000), rng.randrange(9000, 10100), rng.randrange(100)])
        digits = [(v // 10 ** (5 - i)) % 10 for i in range(6)]
        lead = True
        for i, dg in enumerate(digits):
            if lead and dg == 0 and i < 5:
                code = 0
            else:
                lead = False
                code = 0x10 + dg
            pokes[base + i] = code
    else:
        for i in range(6):
            pokes[base + i] = rng.choice([0, 0x10 + rng.randrange(10)])
    for i in range(6):
        pokes[0x72 + i] = rng.choice([0, 0, rng.randrange(10)]) if rng.random() < 0.7 else rng.randrange(10)
    other = 0x2000 + (0x47 if player == 0 else 0x2A)
    for i in range(6):
        pokes[other + i] = rng.choice([0, 0x10 + rng.randrange(10)])
    pokes[0xE8] = rng.randrange(256)
    pokes[0xE9] = rng.randrange(256)
    pokes[0x2000 + 0x29] = rng.choice([0, 0x10 + rng.randrange(10)])
    return run_case("add_score", "", 0x935C, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes, stop_at={0x8D36})


CASES = [speed_step, speed_accumulate, step_object, junction_directions, steer_ghost, update_ghost_stage, add_score]


def main(argv):
    n = int(argv[argv.index("--count") + 1]) if "--count" in argv else 600
    seed = int(argv[argv.index("--seed") + 1]) if "--seed" in argv else 39
    lines = []
    counts = {}
    for case in CASES:
        rng = random.Random(seed * 1000 + len(counts))
        for _ in range(n):
            lines.append(case(rng))
        counts[case.__name__] = n
    if "--write" in argv:
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, "vectors.txt"), "w", newline="\n") as f:
            f.write("\n".join(lines) + "\n")
        print("written %d vectors to %s" % (len(lines), OUT))
        # every table of the analysis database (analysis/db/tables.csv: start, size, bytes): the test checks that the addresses in
        # include/pm/tables.hpp are starts of these tables and that the accessors read the same bytes
        import csv
        n_tab = 0
        with open(os.path.join(OUT, "tables.txt"), "w", newline="\n") as f:
            for r in csv.DictReader(open(os.path.join(ROOT, "analysis", "db", "tables.csv"))):
                start, size = int(r["start"][1:], 16), int(r["size"])
                f.write("%04X;%d;%s\n" % (start, size, bytes(rb(start + k) for k in range(size)).hex()))
                n_tab += 1
        print("written tables.txt (%d tables)" % n_tab)
    else:
        print({"vectors": len(lines), **counts})
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
