#!/usr/bin/env python3
"""ANTIC display list decoding (Stage 64).

decode(read, addr) walks a display list (`read(addr)` returns a byte) and returns the entries and the totals.
Mode heights in scan lines follow the ANTIC documentation (class B): the text modes 2-7 and the map modes 8-F.
"""
MODE_LINES = {2: 8, 3: 10, 4: 8, 5: 16, 6: 8, 7: 16, 8: 8, 9: 4, 0xA: 4, 0xB: 2, 0xC: 1, 0xD: 2, 0xE: 1, 0xF: 1}
MODE_NAME = {2: "text 40x8", 3: "text 40x10", 4: "text 40x8 4-colour", 5: "text 40x16 4-colour", 6: "text 20x8", 7: "text 20x16",
             8: "map 40x8", 9: "map 80x4", 0xA: "map 80x4 4-colour", 0xB: "map 160x2", 0xC: "map 160x1", 0xD: "map 160x2 4-colour", 0xE: "map 160x1 4-colour", 0xF: "map 320x1"}


def decode(read, addr, limit=300):
    """Return (entries, lines, dli_count, end) for the list at `addr`.

    entry = (address, kind, text, scan lines, dli): kind is 'blank', 'mode', 'jump' or 'jvb'.
    """
    ent, lines, dli = [], 0, 0
    a = addr
    for _ in range(limit):
        op = read(a)
        start = a
        a += 1
        low = op & 0x0F
        d = bool(op & 0x80)
        if low == 0:
            n = ((op >> 4) & 7) + 1
            ent.append((start, "blank", "%d blank line(s)" % n, n, d))
            lines += n
            dli += d
        elif low == 1:
            tgt = read(a) | read(a + 1) << 8
            a += 2
            if op & 0x40:
                ent.append((start, "jvb", "jump and wait for vertical blank to $%04X" % tgt, 0, d))
                return ent, lines, dli + d, a
            ent.append((start, "jump", "jump to $%04X" % tgt, 0, d))
            addr = tgt
            a = tgt
            dli += d
        else:
            lms = None
            if op & 0x40:
                lms = read(a) | read(a + 1) << 8
                a += 2
            h = MODE_LINES[low]
            txt = "%s (mode %X)" % (MODE_NAME[low], low) + (", screen at $%04X" % lms if lms is not None else "")
            ent.append((start, "mode", txt, h, d))
            lines += h
            dli += d
    return ent, lines, dli, a
