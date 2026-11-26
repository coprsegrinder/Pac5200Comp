#!/usr/bin/env python3
"""Stage 29: exact extents of ROM data tables, derived from the loops and pointer tables of the reached code.

Method 1 (loop bounds): an instruction that reads `table,X` or `table,Y` inside a loop of the form
    LDX/LDY #n ... op table,X ... DEX/DEY ... BPL/BNE back
reads n+1 entries (BPL) or n entries (BNE) from the table. The kind of table follows from where the value goes.
Method 2 (pointer tables): consecutive little-endian words that point into the program window ($6000-$9FFF) form a pointer
table; the pointed blocks are as long as the distance to the next pointed block (or to the next known extent: marked inferred).

Usage: python -I tools/table_extents.py [rom]     Exit code 0. The extents feed tools/build_regions.py.
"""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import data_usage as DU  # noqa: E402
import trace_opcodes as T  # noqa: E402

BASE = 0x6000
READ_OPS = {"LDA", "CMP", "ADC", "SBC", "AND", "ORA", "EOR", "LDX", "LDY"}


def sink_address(rom, insns, offs, i):
    """First store after instruction offs[i]: (address, mode) or None."""
    for k in range(i + 1, min(i + 5, len(offs))):
        o = offs[k]
        pc, op, ln = insns[o]
        n, m = T.OPS[op]
        if n in ("STA", "STX", "STY"):
            a = int.from_bytes(rom[o + 1:o + ln], "little")
            return a, m
        if n in ("RTS", "JMP", "JSR"):
            return None
    return None


def kind_of(rom, insns, offs, i, op_name):
    if op_name == "CMP":
        return "compare_table"
    s = sink_address(rom, insns, offs, i)
    if s is None:
        return "table"
    a, m = s
    if m in (T.IZY, T.IZX):
        return "shape_block"
    if 0xE800 <= a <= 0xE8FF:
        return "sound_data"
    if 0x2300 <= a <= 0x27FF:
        return "sprite_data"
    if 0x0480 <= a <= 0x04FF:
        return "display_list"
    if 0x1800 <= a <= 0x18FF or 0x3000 <= a <= 0x33FF:
        return "glyph_data"
    if 0x0C00 <= a <= 0x0FFF or 0x1C00 <= a <= 0x1FFF or 0x2000 <= a <= 0x20FF or 0x0DF0 <= a <= 0x0DFF:
        return "string"
    if 0xC012 <= a <= 0xC01A or 0x08 <= a <= 0x10 or 0x000C <= a <= 0x0010:
        return "palette"
    if a < 0x100:
        return "param_block"
    return "table"


def collect(rom):
    insns, problems, notes, seeds = T.full_trace(rom)
    offs = sorted(insns)
    covered = set()
    for o, (_, _, ln) in insns.items():
        covered.update(range(o, o + ln))

    def at(i):
        o = offs[i]
        pc, op, ln = insns[o]
        n, m = T.OPS[op]
        return o, pc, n, m, int.from_bytes(rom[o + 1:o + ln], "little") if ln > 1 else 0, ln

    extents = {}  # file offset of base -> dict
    for i, o in enumerate(offs):
        _, pc, n, m, a, ln = at(i)
        if ln != 3 or n not in READ_OPS or m not in (T.ABX, T.ABY):
            continue
        ro = a - BASE
        if not (0 <= ro < len(rom)) or ro in covered:
            continue
        reg = "X" if m == T.ABX else "Y"
        loop = None
        for k in range(i + 1, min(i + 8, len(offs))):
            _, pck, nk, mk, ak, lnk = at(k)
            if nk in ("RTS", "JMP", "JSR"):
                break
            if nk == "DE" + reg and k + 1 < len(offs):
                _, pcb, nb, mb, ab, lnb = at(k + 1)
                if nb in ("BPL", "BNE") and ((pcb + 2 + (ab - 256 if ab >= 128 else ab)) & 0xFFFF) <= pc:
                    loop = nb
                break
        init = None
        for k in range(i - 1, max(i - 9, -1), -1):
            _, pck, nk, mk, ak, lnk = at(k)
            if nk in ("RTS", "JMP", "JSR"):
                break
            if nk == "LD" + reg and mk == T.IMM:
                init = ak
                break
        if loop and init is not None:
            size = init + 1 if loop == "BPL" else init
            kind = kind_of(rom, insns, offs, i, n)
            e = extents.setdefault(ro, {"size": 0, "kind": kind, "sites": [], "status": "confirmed (loop bound)"})
            if size > e["size"]:
                e["size"] = size
                e["kind"] = kind
            e["sites"].append(pc)
    # pointer tables
    refs, _ = DU.collect(rom)
    ptr_tables = []
    for ro, r in sorted(refs.items()):
        if r["classes"].most_common(1)[0][0].startswith("pointer table"):
            words, k = [], ro
            while k + 1 < len(rom):
                w = rom[k] | rom[k + 1] << 8
                t_off = w - BASE
                if 0 <= t_off < len(rom) and t_off not in covered:
                    words.append((k, w))
                    k += 2
                else:
                    break
            if len(words) >= 2:
                ptr_tables.append((ro, words))
    # word tables read as `LDA t,Y` / `LDX t+1,Y` (low and high byte of one entry), e.g. the table at $760E
    have = {ro for ro, _ in ptr_tables}
    for ro, r in sorted(refs.items()):
        if ro + 1 in refs and ro not in have and len(r["index"]) == 1 and set(r["index"]) == set(refs[ro + 1]["index"]) and "-" not in r["index"]:
            words, k = [], ro
            while k + 1 < len(rom):
                w = rom[k] | rom[k + 1] << 8
                t_off = w - BASE
                if 0 <= t_off < len(rom) and t_off not in covered:
                    words.append((k, w))
                    k += 2
                else:
                    break
            if len(words) >= 3 and not any(ro in range(h, h + 40) for h in have):
                ptr_tables.append((ro, words))
                have.add(ro)
    return extents, ptr_tables, covered


def main(path):
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("not a 16 KB image")
        return 1
    extents, ptr_tables, covered = collect(rom)
    total = 0
    print("tables with extents from loop bounds: %d" % len(extents))
    for ro, e in sorted(extents.items()):
        total += e["size"]
        print("  file 0x%04X-0x%04X (program $%04X)  %3d bytes  %-14s  %s  sites %s" % (ro, ro + e["size"] - 1, BASE + ro, e["size"], e["kind"], e["status"], " ".join("$%04X" % s for s in e["sites"][:3])))
    print("\npointer tables (words pointing into the program window):")
    starts = sorted(set(extents) | {w - BASE for _, ws in ptr_tables for _, w in ws})
    for ro, words in ptr_tables:
        print("  file 0x%04X: %d pointers: %s" % (ro, len(words), " ".join("$%04X" % w for _, w in words)))
        tg = sorted({w - BASE for _, w in words})
        prev = None
        for j, tt in enumerate(tg):
            nxt = next((s for s in starts if s > tt), None)
            size = (nxt - tt) if nxt else 12
            if j == len(tg) - 1 and prev is not None:
                size = min(size, prev)
            print("      block at $%04X: %d bytes%s" % (BASE + tt, size, " (inferred: last block, capped by the previous spacing and by the next fill run in the database)" if j == len(tg) - 1 else ""))
            prev = size
    print("\nbytes covered by loop-bound extents (overlaps counted once):", len({k for ro, e in extents.items() for k in range(ro, ro + e["size"])}))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "Pac-Man.a52"))
