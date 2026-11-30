#!/usr/bin/env python3
"""One-pass replay (Stages 63-64): the ROM's own main-loop pass run in the simulator from a recorded state and compared with Altirra.

For each of four places in a game with stick input the run `replay` recorded the RAM at two consecutive firmware vertical-blank
entries (the state before and after one main-loop pass) and every hardware write.  The replay applies the effect of the vertical
blank to the first image (frame counter, pot values, the game's handler), runs the pass (`$850F` to the next `$850B`) in the
simulator and compares

  * the RAM image with the second image (outside the 15 addresses the handlers and the firmware write),
  * the hardware writes of the pass (sprite positions, audio, colours) with Altirra's, in order and value.

Usage: python -I tools/replay.py [--check] [--mutations]
Run: `python -I tools/dynamic.py replay` (needs Altirra); results in analysis/step29/replay/.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import startup as ST  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STICKS1 = [(1000, 1200, 0x20, 0x72), (1200, 1400, 0xC0, 0x72), (1400, 1600, 0x72, 0x20), (1600, 1800, 0x72, 0xC0)]
SETS = {"replay": ((1100, 1250, 1500, 1700), STICKS1),
        "replay2": ((1950, 2100, 2300, 2500), STICKS1 + [(1800, 2000, 0x20, 0x72), (2000, 2200, 0x72, 0x20), (2200, 2400, 0xC0, 0x72), (2400, 2600, 0x72, 0xC0)])}


def dirof(tag):
    return os.path.join(ROOT, "analysis", "step29", tag)


def have(tag):
    return os.path.exists(os.path.join(dirof(tag), "log.txt"))


def load_log(tag):
    rows = []
    for l in open(os.path.join(dirof(tag), "log.txt"), errors="replace"):
        p = l.split()
        if not p:
            continue
        if p[0] == "V" and len(p) >= 2:
            rows.append(("V", int(p[1])))
        elif p[0] == "H" and len(p) >= 5:
            rows.append(("H", int(p[1], 16), int(p[2], 16), int(p[3], 16), int(p[4])))
    return rows


def pass_writes(rows, f_a):
    """Hardware writes by the cartridge's main-line code between the vertical blank of frame f_a and the next one."""
    i = next(k for k, r in enumerate(rows) if r[0] == "V" and r[1] >= f_a)
    j = next(k for k in range(i + 1, len(rows)) if rows[k][0] == "V")
    f_b = rows[j][1]
    out = []
    for r in rows[i + 1:j]:
        if r[0] == "H" and 0x4000 <= r[3] < 0xC000 and not any(lo <= r[3] < hi for lo, hi in ST.HANDLER_RANGES):
            out.append((r[1], r[2]))
    return rows[i][1], f_b, out


def pots(frame, sticks):
    for a, b, x, y in sticks:
        if a <= frame < b:
            return x, y
    return 0x72, 0x72


def replay(tag, k, rows):
    places, sticks = SETS[tag]
    a = bytearray(open(os.path.join(dirof(tag), "ram_%da.bin" % k), "rb").read())
    b = bytearray(open(os.path.join(dirof(tag), "ram_%db.bin" % k), "rb").read())
    f_a, f_b, ah = pass_writes(rows, places[k])
    st = bytearray(a)
    # the vertical blank between the two images: firmware (frame counter, pots) and the game's handler
    st[0x02] = (st[0x02] + 1) & 0xFF
    if st[0x02] == 0:
        st[0x01] = (st[0x01] + 1) & 0xFF
    px, py = pots(f_a, sticks)
    st[0x11], st[0x12] = px, py
    ST.frame_wait_effect(st)
    final, res = ST.sim(st, 0x850F, {"A": 0, "X": 0, "Y": 0}, ST.MAIN, max_steps=400000)
    return a, b, final, res, ah, (f_a, f_b)


def handler_writes(rows, f_a):
    """Hardware writes by the vertical-blank and display-list handlers between two vertical blanks (in order)."""
    i = next(k for k, r in enumerate(rows) if r[0] == "V" and r[1] >= f_a)
    j = next(k for k in range(i + 1, len(rows)) if rows[k][0] == "V")
    return [(r[1], r[2]) for r in rows[i + 1:j] if r[0] == "H" and (0x85D1 <= r[3] < 0x85E5 or 0x854F <= r[3] < 0x85D1 or 0x751C <= r[3] < 0x7550)]


def handler_replay(ram_a, n_dli):
    """The game's vertical-blank handler and then the display-list handler `n_dli` times in the simulator (the firmware part is not simulated)."""
    st = bytearray(ram_a)
    writes = []
    st, res = ST.sim(st, 0x85D1, {"A": 0, "X": 0, "Y": 0}, 0x85CB, max_steps=2000)
    writes += res.hw_writes
    for _ in range(n_dli):
        vec = st[0x206] | st[0x207] << 8
        st, res = ST.sim(st, vec, {"A": 0, "X": 0, "Y": 0}, 0x85CB, max_steps=2000)
        writes += res.hw_writes
    return writes


def dli_count(ram):
    import antic
    rom = ST.ROM

    def rd(a):
        if a < 0x4000:
            return ram[a]
        return rom[(a - 0x4000) & 0x1FFF if a < 0x8000 else 0x2000 + ((a - 0x8000) & 0x1FFF)]
    return antic.decode(rd, ram[5] | ram[6] << 8)[2]


def checks():
    out = []
    excl = ST.interrupt_written() | ST.FIRMWARE_OWNED
    tot = ok_ram = ok_hw = ok_h = 0
    detail, hdetail = [], []
    for tag in SETS:
        if not have(tag):
            continue
        rows = load_log(tag)
        for k in range(len(SETS[tag][0])):
            a, b, final, res, ah, fr = replay(tag, k, rows)
            diff = ST.compare_ram(final, b, excl)
            sw = list(res.hw_writes)
            tot += 1
            ok_ram += not diff and res.stopped_at == ST.MAIN
            ok_hw += sw == ah
            detail.append((fr[0], res.steps, len(diff), len(sw), len(ah)))
            places = SETS[tag][0]
            hw_a = handler_writes(rows, places[k])
            nd = dli_count(a)
            sim_h = handler_replay(a, nd)
            ok_h += sim_h == hw_a
            hdetail.append((fr[0], nd, len(sim_h), len(hw_a)))
    if tot:
        out.append(("R: one main-loop pass replayed in the simulator reproduces Altirra's RAM after the pass (outside the 15 handler/firmware addresses)",
                    ok_ram == tot and tot >= 4, "%d of %d passes identical (frame, instructions, differing bytes, hw writes sim/Altirra): %s" % (ok_ram, tot, detail)))
        out.append(("R: the vertical-blank handler and the display-list handler replayed in the simulator write the same hardware registers in the same order and with the same values as Altirra's in every frame (the number of display-list interrupts is taken from the decoded display list)",
                    ok_h == tot and tot >= 4, "%d of %d frames identical (frame, DLIs, writes sim/Altirra): %s" % (ok_h, tot, hdetail)))
        out.append(("R: the hardware writes of the replayed pass (sprite positions, audio, colours) equal Altirra's in order and value",
                    ok_hw == tot and tot >= 4, "%d of %d passes identical" % (ok_hw, tot)))
    return out


def main(argv):
    if "--mutations" in argv:
        res = []
        base = {n: ok for n, ok, _ in checks()}
        orig = ST.ROM
        rom = bytearray(orig)
        for i_ in range(9):
            rom[0x2000 + (0x99FD - 0x8000) + i_] ^= 0x01            # the speed table at $99FD
        ST.ROM = bytes(rom)
        now = {n: ok for n, ok, _ in checks()}
        ST.ROM = orig
        lost = [n for n in base if base[n] and not now.get(n, True)]
        res.append(("the movement speed table is changed", bool(lost), lost[0][:70] if lost else "NOT DETECTED"))
        rom = bytearray(orig)
        rom[0x1000 + 0x07] ^= 0x70                                  # the upper stick threshold of $7000 ($A0 to $D0)
        ST.ROM = bytes(rom)
        now = {n: ok for n, ok, _ in checks()}
        ST.ROM = orig
        lost = [n for n in base if base[n] and not now.get(n, True)]
        res.append(("the upper stick threshold is changed", bool(lost), lost[0][:70] if lost else "NOT DETECTED"))
        for label, ok, why in res:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(r[1] for r in res) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:500])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
