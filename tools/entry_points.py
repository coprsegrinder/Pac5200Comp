#!/usr/bin/env python3
"""Stage 18/19: catalogue of entry points, vectors and handler addresses.

Usage: python -I tools/entry_points.py [rom] [--firmware 5200.rom]
Prints: cartridge header entry; hardware vectors and default RAM vectors of the firmware (read from the file and verified against
the code pattern that copies them); vectors installed by the game (found by the rule in tools/trace_opcodes.py); most-called internal
subroutines. Exit code 0 = all internal consistency checks pass.
"""
import os
import sys
from collections import Counter

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402

VEC_NAMES = {0x200: "VINTER (IRQ)", 0x202: "VVBLKI (immediate VBI)", 0x204: "VVBLKD (deferred VBI)", 0x206: "VDSLST (display-list interrupt)",
             0x208: "VKEYBD (keyboard IRQ)", 0x20A: "VKEYPD (keyboard continuation)", 0x20C: "VBRKKY (break key)", 0x20E: "VBREAK (BRK)",
             0x210: "VSERIN", 0x212: "VSEROR", 0x214: "VSEROC", 0x216: "VTIMR1", 0x218: "VTIMR2", 0x21A: "VTIMR4"}


def main(argv):
    path, fwpath = "Pac-Man.a52", None
    i = 0
    while i < len(argv):
        if argv[i] == "--firmware":
            fwpath = argv[i + 1]
            i += 1
        else:
            path = argv[i]
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    ok = True
    insns, problems, notes, seeds = T.full_trace(rom)
    entry = seeds[0]
    print("== cartridge ==")
    print("entry vector $BFFE -> $%04X (file offset 0x%04X)" % (entry, T.cpu_to_offset(entry)))
    print("vectors installed by the game in the console's RAM vector area (rule in trace_opcodes.py):")
    for vec, addr in sorted(T.auto_seeds(rom, insns, with_vectors=True)):
        print("  $%04X %-34s <- $%04X" % (vec, VEC_NAMES.get(vec & ~1, "?"), addr))
    calls = Counter()
    for off, (pc, op, ln) in insns.items():
        if T.OPS[op][0] == "JSR":
            calls[int.from_bytes(rom[off + 1:off + 3], "little")] += 1
    print("distinct JSR targets (internal subroutines):", len(calls))
    print("most-called:", ", ".join("$%04X x%d" % kv for kv in calls.most_common(10)))
    if fwpath:
        fw = open(fwpath, "rb").read()
        print("\n== firmware ==")
        nmi, rst, irq = (fw[0x7FA] | fw[0x7FB] << 8), (fw[0x7FC] | fw[0x7FD] << 8), (fw[0x7FE] | fw[0x7FF] << 8)
        print("hardware vectors: NMI $%04X, RESET $%04X, IRQ $%04X" % (nmi, rst, irq))
        # the reset code copies 12 bytes from a table to $0200: LDX #$0B / LDA table,X / STA $0200,X
        loop = bytes([0xA2, 0x0B, 0xBD])
        k = fw.find(loop)
        tbl_addr = fw[k + 3] | fw[k + 4] << 8 if k >= 0 and fw[k + 5] == 0x9D and fw[k + 6:k + 8] == b"\x00\x02" else None
        check = tbl_addr is not None
        print("default RAM vector table found by pattern at $%04X: %s" % (tbl_addr or 0, "yes" if check else "NO"))
        ok &= check
        if check:
            tb = fw[tbl_addr - 0xF800:tbl_addr - 0xF800 + 12]
            for n in range(6):
                print("  $%04X %-34s default $%04X" % (0x200 + 2 * n, VEC_NAMES[0x200 + 2 * n], tb[2 * n] | tb[2 * n + 1] << 8))
        jmp_inds = []
        for a in range(len(fw) - 2):
            if fw[a] == 0x6C and fw[a + 2] in (0x02, 0xBF):
                jmp_inds.append("$%04X: JMP ($%04X)" % (0xF800 + a, fw[a + 1] | fw[a + 2] << 8))
        print("indirect jumps in firmware (byte pattern 6C xx 02/BF):", ", ".join(jmp_inds))
    print("RESULT:", "consistent" if ok else "INCONSISTENT")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
