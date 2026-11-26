#!/usr/bin/env python3
"""Stage 17: clues about how the original program was built (assembler habits, padding, alignment, idioms).

Everything is derived from the ROM bytes and the reached-code set of tools/trace_opcodes.py. It reports facts;
interpretation lives in docs/toolchain-clues.md. Usage: python -I tools/toolchain_clues.py [rom]
"""
import os
import re
import sys
from collections import Counter

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402

BRANCHES = {"BPL", "BMI", "BVC", "BVS", "BCC", "BCS", "BNE", "BEQ"}
ZP_CAPABLE = {"LDA", "STA", "LDX", "STX", "LDY", "STY", "CMP", "CPX", "CPY", "ADC", "SBC", "AND", "ORA", "EOR", "BIT",
              "INC", "DEC", "ASL", "LSR", "ROL", "ROR"}


def runs_of(data, minlen):
    out, i = [], 0
    while i < len(data):
        j = i
        while j < len(data) and data[j] == data[i]:
            j += 1
        if j - i >= minlen:
            out.append((i, j - 1, data[i]))
        i = j
    return out


def main(path):
    rom = open(path, "rb").read()
    insns, problems, notes, seeds = T.full_trace(rom)

    print("== 1. Text strings ==")
    ascii_runs = [m for m in re.finditer(rb"[\x20-\x7e]{5,}", rom)]
    print("printable ASCII runs >= 5 bytes:", [(hex(m.start()), m.group().decode()) for m in ascii_runs] or "none")
    # screen-code text: bytes whose low 6 bits spell words; look for runs of >= 5 bytes within a single colour set that decode to letters
    sc = []
    letters = set(range(0x21, 0x3B))  # screen codes for A-Z with colour bits 0x00
    def decode(b):
        return chr((b & 0x3F) + 0x20)
    i = 0
    while i < len(rom):
        j = i
        while j < len(rom) and (rom[j] >> 6) == (rom[i] >> 6) and ((rom[j] & 0x3F) in letters or (rom[j] & 0x3F) in (0x00,)):
            j += 1
        if j - i >= 5 and any((rom[k] & 0x3F) != 0 for k in range(i, j)):
            sc.append((i, "".join(decode(b) for b in rom[i:j])))
        i = max(j, i + 1)
    print("screen-code letter runs >= 5 bytes (A-Z/space in one colour set):", [(hex(o), s) for o, s in sc[:12]] or "none")
    print("   (header title at file 0x3FE8 decodes this way; any other hit is a candidate text/data table)")

    print("\n== 2. Padding and gaps ==")
    for lo, hi, v in runs_of(rom, 16):
        print("run of $%02X: file $%04X-$%04X (%d bytes); next byte after run is at file $%04X (page-aligned: %s)" % (
            v, lo, hi, hi - lo + 1, hi + 1, (hi + 1) % 256 == 0))

    print("\n== 3. Addressing-mode habits (reached code) ==")
    absolute_zp = []
    for off, (pc, op, ln) in insns.items():
        name, mode = T.OPS[op]
        if name in ZP_CAPABLE and mode == T.ABS and rom[off + 2] == 0:
            absolute_zp.append((T.canon(off), name, rom[off + 1]))
    print("absolute-mode instructions whose operand is in zero page ($00xx):", len(absolute_zp))
    print("  examples:", ["$%04X %s $%04X" % (a, n, v) for a, n, v in absolute_zp[:8]] or "none")
    zp_forms = sum(1 for (_, op, _) in insns.values() if T.OPS[op][1] in (T.ZP, T.ZPX, T.ZPY))
    print("zero-page-mode instructions:", zp_forms)

    print("\n== 4. Control-flow idioms (reached code) ==")
    offs = sorted(insns)
    nxt = {o: insns[o][2] for o in offs}
    branch_around_jmp = 0
    jmp_to_next = 0
    page_cross = 0
    far_branch = 0
    nbranch = 0
    for o in offs:
        pc, op, ln = insns[o]
        name, mode = T.OPS[op]
        if name in BRANCHES:
            nbranch += 1
            d = rom[o + 1] - 256 if rom[o + 1] >= 128 else rom[o + 1]
            tgt = pc + 2 + d
            if (pc + 2) >> 8 != tgt >> 8:
                page_cross += 1
            if abs(d) >= 100:
                far_branch += 1
            n2 = o + ln
            if n2 in insns and T.OPS[insns[n2][1]][0] == "JMP" and d == 3:
                branch_around_jmp += 1
        if name == "JMP" and mode == T.ABS:
            tgt = int.from_bytes(rom[o + 1:o + 3], "little")
            if tgt == pc + 3:
                jmp_to_next += 1
    print("conditional branches: %d; crossing a page boundary: %d; with |offset| >= 100: %d" % (nbranch, page_cross, far_branch))
    print("'branch around a JMP' (inverted branch over JMP, i.e. long-branch idiom): %d" % branch_around_jmp)
    print("JMP to the very next instruction:", jmp_to_next)
    print("NOP instructions:", sum(1 for (_, op, _) in insns.values() if T.OPS[op][0] == "NOP"))
    print("SEI count:", sum(1 for (_, op, _) in insns.values() if T.OPS[op][0] == "SEI"), "| CLD count:", sum(1 for (_, op, _) in insns.values() if T.OPS[op][0] == "CLD"))

    print("\n== 5. Alignment of call/jump targets (reached code) ==")
    targets = Counter()
    for o in offs:
        pc, op, ln = insns[o]
        name, mode = T.OPS[op]
        if name in ("JSR", "JMP") and mode == T.ABS:
            targets[int.from_bytes(rom[o + 1:o + 3], "little")] += 1
    print("distinct JSR/JMP targets:", len(targets))
    print("targets on a 256-byte boundary:", [hex(t) for t in targets if t % 256 == 0] or "none")
    print("targets on a 16-byte boundary:", sum(1 for t in targets if t % 16 == 0), "of", len(targets), "(random expectation ~ %d)" % round(len(targets) / 16))
    print("most-called routines:", ", ".join("$%04X x%d" % kv for kv in targets.most_common(8)))

    print("\n== 6. Unreached bytes (not FF, not in reached code) ==")
    covered = set()
    for o, (_, _, ln) in insns.items():
        covered.update(range(o, o + ln))
    left = [i for i in range(len(rom)) if rom[i] != 0xFF and i not in covered]
    zeros = sum(1 for i in left if rom[i] == 0)
    print("unreached non-FF bytes: %d (of which 00: %d)" % (len(left), zeros))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "Pac-Man.a52"))
