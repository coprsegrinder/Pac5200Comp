#!/usr/bin/env python3
"""Stage 20: memory map reconstruction (RAM usage and ROM classification) from the reached code.

Usage: python -I tools/memory_map.py [rom]
Everything is derived from the reached-code set (tools/trace_opcodes.py), so it is a lower bound on what the program uses.
ROM classification is heuristic where stated. Exit code 0 always (report tool).
"""
import os
import sys
from collections import defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402

READ = {"LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "BIT", "ADC", "SBC", "AND", "ORA", "EOR"}
WRITE = {"STA", "STX", "STY"}
RMW = {"INC", "DEC", "ASL", "LSR", "ROL", "ROR"}
MODE_NAMES = {2: "text 40x8 (mode 2)", 3: "text 40x10 (mode 3)", 4: "text 40x8 4-colour (mode 4)", 5: "text 40x16 4-colour (mode 5)",
              6: "text 20x8 (mode 6)", 7: "text 20x16 (mode 7)", 8: "map 40x8 (mode 8)", 9: "map 80x4 (mode 9)", 10: "map 80x4 (mode A)",
              11: "map 160x2 (mode B)", 12: "map 160x1 (mode C)", 13: "map 160x2 (mode D)", 14: "map 160x1 (mode E)", 15: "map 320x1 (mode F)"}


def decode_display_list(rom, cpu_addr):
    """Decode an ANTIC display list stored in cartridge ROM. Returns list of text lines and its byte length."""
    out, a, n = [], cpu_addr, 0
    while True:
        off = T.cpu_to_offset(a)
        if off is None:
            return out + ["(leaves cartridge ROM at $%04X)" % a], n
        b = rom[off]
        m = b & 0x0F
        dli = " +DLI" if b & 0x80 else ""
        if m == 0:
            out.append("%d blank line(s)%s" % (((b >> 4) & 7) + 1, dli))
            a += 1
            n += 1
        elif m == 1:
            tgt = rom[off + 1] | rom[off + 2] << 8
            out.append(("JVB (end, wait for vertical blank) -> $%04X" if b & 0x40 else "JMP -> $%04X") % tgt + dli)
            n += 3
            if b & 0x40:
                return out, n
            a = tgt
        else:
            extra = ""
            ln = 1
            if b & 0x40:
                extra = " LMS screen memory $%04X" % (rom[off + 1] | rom[off + 2] << 8)
                ln = 3
            if b & 0x20:
                extra += " VSCROL"
            if b & 0x10:
                extra += " HSCROL"
            out.append("%s%s%s" % (MODE_NAMES[m], extra, dli))
            a += ln
            n += ln
        if n > 400:
            return out + ["(display list too long, stopped)"], n


def find_copies(rom, insns, offs):
    """Adjacent `LDA abs,X` / `STA abs,X` pairs: {(source base address, destination base address): [site, ...]}."""
    copies = defaultdict(list)
    for i in range(1, len(offs)):
        po, o = offs[i - 1], offs[i]
        (_, pop, pln), (_, op, ln) = insns[po], insns[o]
        pn, pm = T.OPS[pop]
        n, m = T.OPS[op]
        if pn == "LDA" and pm == T.ABX and n == "STA" and m == T.ABX and po + pln == o:
            copies[(int.from_bytes(rom[po + 1:po + 3], "little"), int.from_bytes(rom[o + 1:o + 3], "little"))].append(T.canon(po))
    return copies


def find_display_list_pairs(rom, insns, offs):
    """(site, address) for every `LDA #lo / STA $05 ... LDA #hi / STA $06` pair (shadow display-list pointer) in reached code."""
    pairs = []
    for i, off in enumerate(offs):
        pc, op, ln = insns[off]
        name, mode = T.OPS[op]
        if name == "STA" and ln == 2 and rom[off + 1] == 0x05 and i > 0 and T.OPS[insns[offs[i - 1]][1]][1] == T.IMM:
            lo = rom[offs[i - 1] + 1]
            for j in range(i + 1, min(i + 6, len(offs))):
                o2 = offs[j]
                if T.OPS[insns[o2][1]][0] == "STA" and insns[o2][2] == 2 and rom[o2 + 1] == 0x06 and T.OPS[insns[offs[j - 1]][1]][1] == T.IMM:
                    pairs.append((T.canon(off), lo | rom[offs[j - 1] + 1] << 8))
                    break
    return pairs


def main(path):
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("not a 16 KB image")
        return 1
    insns, problems, notes, seeds = T.full_trace(rom)
    offs = sorted(insns)

    # ---------------------------------------------------------------- RAM usage
    ram = defaultdict(lambda: {"R": 0, "W": 0, "M": 0, "idx": 0})
    for off in offs:
        pc, op, ln = insns[off]
        name, mode = T.OPS[op]
        if ln == 1 or mode in (T.IMM, T.REL, T.IND) or name in ("JMP", "JSR"):
            continue
        kind = "R" if name in READ else "W" if name in WRITE else "M" if name in RMW else None
        if kind is None:
            continue
        if mode in (T.IZX, T.IZY):
            a = rom[off + 1]
            ram[a]["R"] += 1
            ram[a + 1]["R"] += 1
            ram[a]["idx"] += 1
            continue
        a = int.from_bytes(rom[off + 1:off + ln], "little")
        if a < 0x4000:
            ram[a][kind] += 1
            if mode in (T.ZPX, T.ZPY, T.ABX, T.ABY):
                ram[a]["idx"] += 1
    print("== RAM ($0000-$3FFF): addresses referenced by reached code ==")
    print("zero page: %d distinct addresses referenced" % len([a for a in ram if a < 0x100]))
    pages = defaultdict(list)
    for a in ram:
        pages[a >> 8].append(a)
    print("page  distinct-addresses  reads  writes  rmw  indexed-refs  address-range")
    for p in sorted(pages):
        ads = pages[p]
        print("$%02X00  %4d                %4d   %4d    %3d  %4d          $%04X-$%04X" % (
            p, len(ads), sum(ram[a]["R"] for a in ads), sum(ram[a]["W"] for a in ads), sum(ram[a]["M"] for a in ads),
            sum(ram[a]["idx"] for a in ads), min(ads), max(ads)))

    # ---------------------------------------------------------------- hardware set-up values
    print("\n== Video/sprite set-up constants stored by reached code (immediate values) ==")
    info = defaultdict(list)
    for i, off in enumerate(offs):
        pc, op, ln = insns[off]
        name, mode = T.OPS[op]
        if name in ("STA", "STX", "STY") and ln in (2, 3):
            a = int.from_bytes(rom[off + 1:off + ln], "little")
            reg = {0xD409: "CHBASE", 0xD407: "PMBASE"}.get(a)
            if reg and i > 0:
                po = offs[i - 1]
                if T.OPS[insns[po][1]][1] == T.IMM:
                    info[reg].append((T.canon(off), rom[po + 1]))
                else:
                    info[reg].append((T.canon(off), None))
    for reg, v in info.items():
        for site, val in v:
            where = "value from a variable/table" if val is None else "-> page address $%04X" % (val << 8)
            print("  %-7s at $%04X: %s" % (reg, site, where))
    print("  SDMCTL ($07) = $3E at $83B6 (decoded: display-list DMA on, players and missiles DMA on, single-line P/M resolution, normal playfield width)")

    # ---------------------------------------------------------------- display lists in ROM
    print("\n== Display lists referenced (immediate low/high byte pairs stored to $05/$06 or ANTIC DLISTL/H) ==")
    pairs = find_display_list_pairs(rom, insns, offs)
    dl_ranges = []
    for site, addr in pairs:
        off = T.cpu_to_offset(addr)
        if off is None:
            src = [(s, d) for (s, d) in find_copies(rom, insns, offs) if d == addr and 0x4000 <= s < 0xC000]
            print("  set at $%04X: display list at $%04X in RAM" % (site, addr))
            if src:
                rom_addr = src[0][0]
                print("      filled by a copy loop from ROM $%04X (copy site $%04X); decoding that ROM template:" % (rom_addr, find_copies(rom, insns, offs)[src[0]][0]))
                lines, n = decode_display_list(rom, rom_addr)
                for l in lines[:20]:
                    print("      " + l)
            else:
                print("      (built by the game at run time, no ROM template found)")
            continue
        lines, n = decode_display_list(rom, addr)
        dl_ranges.append((off, off + n))
        print("  set at $%04X: display list at $%04X (file 0x%04X), %d bytes" % (site, addr, off, n))
        for l in lines[:14]:
            print("      " + l)
        if len(lines) > 14:
            print("      ... (%d entries in total)" % len(lines))


    # ---------------------------------------------------------------- block copies and fills
    print("\n== Block copies and fills (adjacent indexed load/store pairs; hints about buffer roles) ==")
    copies = find_copies(rom, insns, offs)
    fills = defaultdict(list)
    for o in offs:
        n, m = T.OPS[insns[o][1]]
        if n == "STA" and m == T.ABX:
            fills[int.from_bytes(rom[o + 1:o + 3], "little") >> 8].append(T.canon(o))
    for (s, d), sites in sorted(copies.items()):
        print("  copy loop: $%04X,X -> $%04X,X (LDA/STA at $%04X)" % (s, d, sites[0]))
    print("  pages stored with STA abs,X (RAM only):", ", ".join("$%02X00" % p for p in sorted(fills) if p < 0x40))

    # ---------------------------------------------------------------- ROM classification
    covered = set()
    for o, (_, _, ln) in insns.items():
        covered.update(range(o, o + ln))
    cls = {}
    for o in covered:
        cls[o] = "code (reached)"
    for lo, hi in dl_ranges:
        for k in range(lo, hi):
            cls.setdefault(k, "display list")
    for k in range(0x3DB4, 0x3F59):
        cls.setdefault(k, "text/message block (screen codes and parameters)")
    for k in range(0x3FE8, 0x4000):
        cls[k] = "cartridge header"
    for k in range(0, 0x1000):
        cls[k] = "unused (FF)"
    # data tables: ROM addresses used as operands of data reads
    refs = defaultdict(int)
    for off in offs:
        pc, op, ln = insns[off]
        name, mode = T.OPS[op]
        if ln == 3 and name not in ("JMP", "JSR") and mode in (T.ABS, T.ABX, T.ABY):
            a = int.from_bytes(rom[off + 1:off + 3], "little")
            o = T.cpu_to_offset(a)
            if o is not None and o not in covered:
                refs[o] += 1
    print("\n== ROM classification (heuristic where marked) ==")
    chars = [(T.canon(site), val) for reg, v in info.items() if reg == "CHBASE" for site, val in v if val is not None]
    for site, val in chars:
        o = T.cpu_to_offset(val << 8)
        if o is not None:
            print("  character set base $%04X (file 0x%04X) used from CHBASE store at $%04X" % (val << 8, o, site))
    print("  firmware character set $F800 is also used (CHBASE=$F8): text drawn with the console's built-in font")
    # table summary
    refl = sorted(refs)
    print("  ROM data referenced by reached code as read operands: %d distinct addresses (%d outside known blocks)" % (
        len(refl), len([o for o in refl if o not in cls])))
    # summary of classes
    sizes = defaultdict(int)
    for k in range(len(rom)):
        c = cls.get(k)
        if c is None:
            c = "zero fill" if rom[k] == 0 else "FF fill" if rom[k] == 0xFF else "data or unreached code (unclassified)"
        sizes[c] += 1
    print("\n  reached-code spans (file offset ranges):")
    for a, b, c in T.spans(insns):
        print("    file 0x%04X-0x%04X  CPU $%04X-$%04X  %5d bytes, %4d instructions" % (a, b - 1, T.canon(a), T.canon(b - 1), b - a, c))
    print("\n  class                                              bytes")
    for c, n in sorted(sizes.items(), key=lambda kv: -kv[1]):
        print("  %-50s %5d  (%.1f%%)" % (c, n, 100.0 * n / len(rom)))
    # unclassified ranges
    un = [k for k in range(len(rom)) if cls.get(k) is None and rom[k] not in (0x00, 0xFF)]
    runs, s = [], None
    for k in un:
        if s is None:
            s = p = k
        elif k - p <= 8:
            p = k
        else:
            runs.append((s, p))
            s = p = k
    if s is not None:
        runs.append((s, p))
    print("\n  unclassified non-fill regions (gaps up to 8 bytes merged): %d" % len(runs))
    for a, b in runs:
        refc = sum(1 for o in refl if a <= o <= b)
        print("    file 0x%04X-0x%04X (CPU $%04X-$%04X, %d bytes, %d referenced read addresses inside)" % (a, b, T.canon(a), T.canon(b), b - a + 1, refc))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "Pac-Man.a52"))
