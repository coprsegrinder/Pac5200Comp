#!/usr/bin/env python3
"""Stage 13/14: identify the instruction set actually used by the program's code.

Recursive-descent tracer. Starting at the cartridge entry vector (and optional extra seeds), it follows
JMP/JSR/branches, decodes each reached instruction and reports an opcode census. It flags
  * undocumented ("illegal") NMOS opcodes,
  * opcodes that exist only on the 65C02 family,
  * decimal-mode use (SED), BRK, and execution that runs into erased (FF) data,
  * unresolved indirect jumps and calls into the firmware area.
Optional --crosscheck: re-decodes the reached bytes with cc65's da65 (independent decoder) and compares
instruction counts per contiguous span.

Usage: python -I tools/trace_opcodes.py [rom] [--seed ADDR ...] [--crosscheck] [--list-reached]
Exit code 0 = no problems found in reached code (and cross-check agrees if requested).
Memory model (finding F-029): file 0x0000-0x1FFF at $4000-$7FFF (mirrored), 0x2000-0x3FFF at $8000-$BFFF (mirrored).
"""
import os
import re
import subprocess
import sys
import tempfile
from collections import Counter

# ---------------------------------------------------------------- opcode table (documented NMOS 6502)
IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)
LEN = {IMP: 1, ACC: 1, IMM: 2, ZP: 2, ZPX: 2, ZPY: 2, ABS: 3, ABX: 3, ABY: 3, IND: 3, IZX: 2, IZY: 2, REL: 2}

OPS = {}


def _add(op, name, mode):
    assert op not in OPS, hex(op)
    OPS[op] = (name, mode)


_g1 = ["ORA", "AND", "EOR", "ADC", "STA", "LDA", "CMP", "SBC"]
_m1 = [IZX, ZP, IMM, ABS, IZY, ZPX, ABY, ABX]
for a, n in enumerate(_g1):
    for b, m in enumerate(_m1):
        if n == "STA" and m == IMM:
            continue
        _add((a << 5) | (b << 2) | 1, n, m)

_g2 = ["ASL", "ROL", "LSR", "ROR", "STX", "LDX", "DEC", "INC"]
for a, n in enumerate(_g2):
    for b, m in ((1, ZP), (3, ABS), (5, ZPX), (7, ABX), (2, ACC), (0, IMM)):
        op = (a << 5) | (b << 2) | 2
        if n in ("ASL", "ROL", "LSR", "ROR"):
            if b == 0:
                continue
        elif n == "STX":
            if b in (0, 2, 7):
                continue
            if b == 5:
                m = ZPY
        elif n == "LDX":
            if b == 2:
                continue
            if b == 5:
                m = ZPY
            if b == 7:
                m = ABY
        else:  # DEC, INC
            if b in (0, 2):
                continue
        _add(op, n, m)

for op, n, m in [(0x24, "BIT", ZP), (0x2C, "BIT", ABS), (0x4C, "JMP", ABS), (0x6C, "JMP", IND),
                 (0x84, "STY", ZP), (0x8C, "STY", ABS), (0x94, "STY", ZPX),
                 (0xA0, "LDY", IMM), (0xA4, "LDY", ZP), (0xAC, "LDY", ABS), (0xB4, "LDY", ZPX), (0xBC, "LDY", ABX),
                 (0xC0, "CPY", IMM), (0xC4, "CPY", ZP), (0xCC, "CPY", ABS),
                 (0xE0, "CPX", IMM), (0xE4, "CPX", ZP), (0xEC, "CPX", ABS),
                 (0x20, "JSR", ABS), (0x00, "BRK", IMP), (0x40, "RTI", IMP), (0x60, "RTS", IMP),
                 (0x08, "PHP", IMP), (0x28, "PLP", IMP), (0x48, "PHA", IMP), (0x68, "PLA", IMP),
                 (0x88, "DEY", IMP), (0xA8, "TAY", IMP), (0xC8, "INY", IMP), (0xE8, "INX", IMP),
                 (0x18, "CLC", IMP), (0x38, "SEC", IMP), (0x58, "CLI", IMP), (0x78, "SEI", IMP),
                 (0x98, "TYA", IMP), (0xB8, "CLV", IMP), (0xD8, "CLD", IMP), (0xF8, "SED", IMP),
                 (0x8A, "TXA", IMP), (0x9A, "TXS", IMP), (0xAA, "TAX", IMP), (0xBA, "TSX", IMP),
                 (0xCA, "DEX", IMP), (0xEA, "NOP", IMP)]:
    _add(op, n, m)
for i, n in enumerate(["BPL", "BMI", "BVC", "BVS", "BCC", "BCS", "BNE", "BEQ"]):
    _add((i << 5) | 0x10, n, REL)

assert len(OPS) == 151, len(OPS)

# Opcodes that exist only on the 65C02 family (core set, used only to label findings; any opcode outside
# the documented NMOS table is reported regardless of label).
C02_ONLY = {0x80, 0x04, 0x0C, 0x14, 0x1C, 0x1A, 0x3A, 0x5A, 0x7A, 0xDA, 0xFA, 0x64, 0x74, 0x9C, 0x9E, 0x7C, 0x89,
            0x12, 0x32, 0x52, 0x72, 0x92, 0xB2, 0xD2, 0xF2, 0x34, 0x3C}

# ---------------------------------------------------------------- memory model
CHIP = 0x2000


def cpu_to_offset(addr):
    if 0x4000 <= addr <= 0x7FFF:
        return addr & 0x1FFF
    if 0x8000 <= addr <= 0xBFFF:
        return CHIP + (addr & 0x1FFF)
    return None


def canon(off):
    """Canonical CPU address of a file offset (first mapping)."""
    return 0x4000 + off if off < CHIP else 0x8000 + (off - CHIP)


def trace(rom, seeds, mapper=None, canonf=None):
    mapper = mapper or cpu_to_offset
    canonf = canonf or canon
    work = list(seeds)
    insns = {}          # file offset -> (cpu_addr_used, opcode, length)
    problems = []
    notes = {"indirect": [], "firmware_calls": Counter(), "outside": [], "sed": [], "brk": [], "into_ff": [], "overlap": []}
    while work:
        pc = work.pop()
        while True:
            off = mapper(pc)
            if off is None:
                notes["outside"].append(pc)
                break
            if off in insns:
                break
            op = rom[off]
            if op not in OPS:
                kind = "65C02-only" if op in C02_ONLY else "not in documented NMOS set (undocumented opcode, or 65C02 bit-op)"
                problems.append((canonf(off), op, kind))
                insns[off] = (pc, op, 1)
                break
            name, mode = OPS[op]
            ln = LEN[mode]
            if off + ln > len(rom):
                break
            insns[off] = (pc, op, ln)
            nxt = pc + ln
            arg = int.from_bytes(rom[off + 1:off + ln], "little") if ln > 1 else 0
            if op == 0xFF:
                break
            if name == "SED":
                notes["sed"].append(canonf(off))
            if name == "BRK":
                notes["brk"].append(canonf(off))
                break
            if mode == REL:
                tgt = (nxt + (arg - 256 if arg >= 128 else arg)) & 0xFFFF
                work.append(tgt)
            elif name == "JMP" and mode == ABS:
                work.append(arg)
                break
            elif name == "JMP" and mode == IND:
                notes["indirect"].append((canonf(off), arg))
                break
            elif name == "JSR":
                if arg >= 0xC000:
                    notes["firmware_calls"][arg] += 1
                else:
                    work.append(arg)
            elif name in ("RTS", "RTI"):
                break
            pc = nxt
    # overlapping instructions (jump into the middle of another instruction)
    covered = {}
    for off, (_, _, ln) in insns.items():
        for k in range(off, off + ln):
            if k in covered and covered[k] != off:
                notes["overlap"].append((canonf(off), canonf(covered[k])))
            covered[k] = off
    for off, (_, op, _) in insns.items():
        if rom[off:off + 2] == b"\xff\xff" and op == 0xFF:
            notes["into_ff"].append(canonf(off))
    return insns, problems, notes


def auto_seeds(rom, insns, lo=0x0200, hi=0x021F, with_vectors=False):
    """Interrupt/handler addresses installed by reached code.

    Rule (evidence-based, no guessing): inside reached code, `LDA/LDX/LDY #imm` immediately followed by the matching `STA/STX/STY abs`
    to the console's RAM vector area $0200-$021F gives one byte; a low/high byte pair stored to adjacent
    addresses (a, a+1) is taken as a 16-bit code address and used as an extra trace seed.
    """
    offs = sorted(insns)
    sites = []  # (index in offs, address stored to, immediate value)
    for i in range(1, len(offs)):
        o_prev, o = offs[i - 1], offs[i]
        _, op, ln = insns[o]
        _, pop, pln = insns[o_prev]
        if op in OPS and ln == 3 and pop in OPS and OPS[pop][1] == IMM and o_prev + pln == o                 and (OPS[pop][0], OPS[op][0]) in (("LDA", "STA"), ("LDX", "STX"), ("LDY", "STY")):
            a = int.from_bytes(rom[o + 1:o + 3], "little")
            if lo <= a <= hi:
                sites.append((i, a, rom[o_prev + 1]))
    found = []
    pairs = []
    for k, (i, a, v) in enumerate(sites):
        for (i2, a2, v2) in sites[k + 1:k + 3]:          # the partner store follows within the next two such stores
            if a2 == a + 1 and i2 - i <= 6:
                addr = v | (v2 << 8)
                if addr not in found:
                    found.append(addr)
                if (a, addr) not in pairs:
                    pairs.append((a, addr))
                break
    if with_vectors:
        return pairs
    return found


def full_trace(rom, extra_seeds=()):
    """Trace from the entry vector, the extra seeds and every handler address found by auto_seeds().
    Returns (instructions, problems, notes, seeds)."""
    entry = rom[cpu_to_offset(0xBFFE)] | (rom[cpu_to_offset(0xBFFF)] << 8)
    seeds = [entry] + list(extra_seeds)
    insns, problems, notes = trace(rom, seeds)
    while True:
        new_seeds = [s for s in auto_seeds(rom, insns) if s not in seeds]
        if not new_seeds:
            break
        seeds += new_seeds
        insns, problems, notes = trace(rom, seeds)
    return insns, problems, notes, seeds


def spans(insns):
    """Contiguous spans of instructions: list of (start_off, end_off_exclusive, count)."""
    out, cur = [], None
    for off in sorted(insns):
        ln = insns[off][2]
        if cur and cur[1] == off:
            cur[1] = off + ln
            cur[2] += 1
        else:
            if cur:
                out.append(tuple(cur))
            cur = [off, off + ln, 1]
    if cur:
        out.append(tuple(cur))
    return out


def crosscheck(rom, insns):
    """Disassemble every reached span with da65 and compare instruction counts."""
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    da65 = os.path.join(root, "tools", "external", "cc65", "bin", "da65.exe")
    if not os.path.exists(da65):
        print("crosscheck: da65 not found, skipped")
        return None
    bad = 0
    sp = spans(insns)
    with tempfile.TemporaryDirectory() as d:
        binp = os.path.join(d, "rom.bin")
        open(binp, "wb").write(rom)
        for (a, b, cnt) in sp:
            inf = os.path.join(d, "s.inf")
            open(inf, "w").write('GLOBAL { INPUTOFFS %d; INPUTSIZE %d; STARTADDR $%04X; CPU "6502"; COMMENTS 0; };\n'
                                 % (a, b - a, canon(a)))
            out = os.path.join(d, "s.s")
            r = subprocess.run([da65, "-i", inf, binp, "-o", out], capture_output=True, text=True)
            lines = open(out).read().split("\n")
            n = sum(1 for l in lines if re.match(r"^(?:[A-Za-z0-9_]+:\s+|\s{8})[a-z]{3}(?:\s|$)", l))
            nb = sum(1 for l in lines if l.strip().startswith(".byte"))
            if r.returncode != 0 or n != cnt or nb:
                bad += 1
                print("  MISMATCH span $%04X-$%04X: mine=%d da65=%d (.byte lines=%d, rc=%d)" % (canon(a), canon(b - 1), cnt, n, nb, r.returncode))
    print("crosscheck: %d spans compared with da65, %d mismatches" % (len(sp), bad))
    return bad == 0


def main(argv):
    path = "Pac-Man.a52"
    seeds_extra, do_cross, listing, fw_path = [], False, False, None
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--seed":
            seeds_extra.append(int(argv[i + 1].replace("$", "0x"), 16) if argv[i + 1].lower().startswith(("0x", "$")) else int(argv[i + 1], 16))
            i += 1
        elif a == "--crosscheck":
            do_cross = True
        elif a == "--firmware":
            fw_path = argv[i + 1]
            i += 1
        elif a == "--list-reached":
            listing = True
        else:
            path = a
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("not a 16 KB image")
        return 1
    if fw_path:
        fw = open(fw_path, "rb").read()
        if len(fw) != 2048:
            print("firmware must be 2048 bytes")
            return 1
        fmap = lambda a: a - 0xF800 if 0xF800 <= a <= 0xFFFF else None
        # Reset, NMI and IRQ vectors at $FFFA-$FFFF (5200 firmware vectors; values read from the file)
        vecs = [fw[0x7FA] | (fw[0x7FB] << 8), fw[0x7FC] | (fw[0x7FD] << 8), fw[0x7FE] | (fw[0x7FF] << 8)]
        finsns, fprob, fnotes = trace(fw, vecs, fmap, lambda off: 0xF800 + off)
        fcensus = Counter(OPS[op][0] for (_, op, _) in finsns.values() if op in OPS)
        print("--- firmware trace (seeds: vectors %s) ---" % ", ".join("$%04X" % v for v in vecs))
        print("reached: %d instructions, %d bytes; distinct mnemonics: %d" % (len(finsns), sum(v[2] for v in finsns.values()), len(fcensus)))
        print("undocumented / 65C02-only opcodes reached:", fprob if fprob else "none")
        print("SED at:", ["$%04X" % a for a in fnotes["sed"]] or "none", "| BRK at:", ["$%04X" % a for a in fnotes["brk"]] or "none")
        print("unresolved indirect jumps:", ["$%04X: JMP ($%04X)" % x for x in fnotes["indirect"]] or "none")
        print("--- cartridge trace ---")
    entry = rom[cpu_to_offset(0xBFFE)] | (rom[cpu_to_offset(0xBFFF)] << 8)
    insns, problems, notes, seeds = full_trace(rom, seeds_extra)
    census = Counter(OPS[op][0] for (_, op, _) in insns.values() if op in OPS)
    nbytes = sum(v[2] for v in insns.values())
    print("entry vector: $%04X; extra seeds found by the handler-install rule or given on the command line:" % entry, ", ".join("$%04X" % s for s in seeds[1:]) or "none")
    print("reached: %d instructions, %d bytes (%.1f%% of the file; %.1f%% of the non-FF bytes)" % (
        len(insns), nbytes, 100.0 * nbytes / len(rom), 100.0 * nbytes / (len(rom) - rom.count(b"\xff"))))
    print("distinct opcodes: %d, distinct mnemonics: %d" % (len({v[1] for v in insns.values()}), len(census)))
    print("mnemonics:", ", ".join("%s=%d" % kv for kv in sorted(census.items())))
    print("undocumented / 65C02-only opcodes reached:", problems if problems else "none")
    print("SED (decimal mode) at:", ["$%04X" % a for a in notes["sed"]] or "none")
    print("BRK reached at:", ["$%04X" % a for a in notes["brk"]] or "none")
    print("unresolved indirect jumps:", ["$%04X: JMP ($%04X)" % x for x in notes["indirect"]] or "none")
    print("JSR into firmware/hardware area ($C000+):", ", ".join("$%04X x%d" % kv for kv in sorted(notes["firmware_calls"].items())) or "none")
    print("flow leaving cartridge space (other than the above):", ["$%04X" % a for a in sorted(set(notes["outside"]))] or "none")
    print("instruction overlaps (jump into middle of an instruction):", notes["overlap"][:10] or "none")
    if listing:
        for off in sorted(insns):
            print("  $%04X  %s" % (canon(off), OPS[insns[off][1]][0] if insns[off][1] in OPS else "???"))
    ok = not problems and not notes["overlap"] and not notes["brk"]
    if fw_path:
        ok = ok and not fprob
    if do_cross:
        c = crosscheck(rom, insns)
        ok = ok and (c is not False)
    print("RESULT:", "no problems in reached code" if ok else "PROBLEMS FOUND (see above)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
