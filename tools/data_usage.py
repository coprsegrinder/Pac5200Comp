#!/usr/bin/env python3
"""Stage 24: classify ROM data by how the reached code uses it.

For every instruction in reached code that reads a ROM address as data (abs, abs,X, abs,Y operands outside reached code),
the next few instructions are inspected to see where the value goes (a POKEY or GTIA register, sprite memory, screen RAM,
a zero-page pointer, a comparison ...). References are grouped by base address and, where several bases are a small fixed
distance apart, into interleaved record tables.

Usage: python -I tools/data_usage.py [rom] [--csv path]
The classification is a lower bound (only reached code) and a heuristic; each group carries its evidence (sites). Exit code 0.
"""
import os
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402

CLASSES = ["sound (POKEY)", "colour (GTIA/shadow)", "sprite position/size (GTIA)", "sprite shape (player/missile RAM)",
           "block copied through a zero-page pointer", "screen/character RAM data", "pointer table (lo/hi pairs)",
           "compare table", "arithmetic table", "parameter table (zero page)", "display-list template", "other"]


def sink_class(rom, insns, offs, i, base_op):
    """Where does the value loaded by instruction offs[i] go? Looks at up to 4 following instructions."""
    n, m = T.OPS[insns[offs[i]][1]]
    if n in ("CMP", "CPX", "CPY", "BIT"):
        return "compare table"
    if n in ("ADC", "SBC"):
        return "arithmetic table"
    # pointer table: LDA base,Y / STA zp / INY (or INX) / LDA base,Y  (the same base read twice, one index apart)
    seen_step = False
    for k in range(i + 1, min(i + 6, len(offs))):
        o = offs[k]
        pc, op, ln = insns[o]
        n2, m2 = T.OPS[op]
        if n2 in ("INY", "INX"):
            seen_step = True
        elif seen_step and n2 == "LDA" and ln == 3 and int.from_bytes(rom[o + 1:o + 3], "little") == base_op:
            return "pointer table (lo/hi pairs)"
    for k in range(i + 1, min(i + 5, len(offs))):
        o = offs[k]
        pc, op, ln = insns[o]
        n2, m2 = T.OPS[op]
        if n2 in ("STA", "STX", "STY"):
            if m2 in (T.IZY, T.IZX):
                return "block copied through a zero-page pointer"
            a = int.from_bytes(rom[o + 1:o + ln], "little")
            if ln == 3 and 0xE800 <= a <= 0xE8FF:
                return "sound (POKEY)"
            if ln == 3 and 0xC012 <= a <= 0xC01A:
                return "colour (GTIA/shadow)"
            if ln == 3 and 0xC000 <= a <= 0xC011:
                return "sprite position/size (GTIA)"
            if ln == 3 and 0x2300 <= a <= 0x27FF:
                return "sprite shape (player/missile RAM)"
            if ln == 3 and (0x0C00 <= a <= 0x0FFF or 0x1800 <= a <= 0x1FFF or 0x2000 <= a <= 0x20FF or 0x0DF0 <= a <= 0x0DFF):
                return "screen/character RAM data"
            if ln == 3 and 0x0480 <= a <= 0x04FF:
                return "display-list template"
            if ln == 2:
                if 0x08 <= a <= 0x10:
                    return "colour (GTIA/shadow)"
                return "parameter table (zero page)"
            if ln == 3 and a < 0x4000:
                return "parameter table (zero page)" if a < 0x100 else "screen/character RAM data"
    return "other"


def collect(rom):
    insns, problems, notes, seeds = T.full_trace(rom)
    offs = sorted(insns)
    covered = set()
    for o, (_, _, ln) in insns.items():
        covered.update(range(o, o + ln))
    refs = defaultdict(lambda: {"sites": [], "classes": Counter(), "index": Counter(), "ops": Counter()})
    for i, o in enumerate(offs):
        pc, op, ln = insns[o]
        n, m = T.OPS[op]
        if ln == 3 and n not in ("JMP", "JSR", "STA", "STX", "STY") and m in (T.ABS, T.ABX, T.ABY):
            a = int.from_bytes(rom[o + 1:o + 3], "little")
            ro = T.cpu_to_offset(a)
            if ro is not None and ro not in covered:
                r = refs[ro]
                r["sites"].append(T.canon(o))
                r["classes"][sink_class(rom, insns, offs, i, a)] += 1
                r["index"]["X" if m == T.ABX else "Y" if m == T.ABY else "-"] += 1
                r["ops"][n] += 1
    return refs, insns


def groups(refs):
    """Chain bases that are a constant small distance apart (interleaved record tables)."""
    bases = sorted(refs)
    out, i = [], 0
    while i < len(bases):
        j = i
        if i + 1 < len(bases) and 0 < bases[i + 1] - bases[i] <= 8:
            step = bases[i + 1] - bases[i]
            j = i + 1
            while j + 1 < len(bases) and bases[j + 1] - bases[j] == step:
                j += 1
        out.append((bases[i:j + 1], (bases[i + 1] - bases[i]) if j > i else 0))
        i = j + 1
    return out


def main(argv):
    path, csvp = "Pac-Man.a52", None
    i = 0
    while i < len(argv):
        if argv[i] == "--csv":
            csvp = argv[i + 1]
            i += 1
        else:
            path = argv[i]
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("not a 16 KB image")
        return 1
    refs, insns = collect(rom)
    gs = groups(refs)
    print("ROM data referenced by reached code: %d distinct base addresses in %d groups" % (len(refs), len(gs)))
    cat_total = Counter()
    rows = []
    for bases, step in gs:
        cls = Counter()
        sites = []
        for b in bases:
            cls.update(refs[b]["classes"])
            sites += refs[b]["sites"]
        top = cls.most_common(1)[0][0]
        cat_total[top] += 1
        kind = "single base" if len(bases) == 1 else "%d bases, stride %d (interleaved record table, %d columns)" % (len(bases), step, len(bases))
        rows.append((bases[0], bases[-1], kind, top, sorted(set(sites))))
    print("\ngroups by class: " + ", ".join("%s: %d" % kv for kv in cat_total.most_common()))
    print("\nfile offset      CPU       group                                                          class                                    sites")
    for a, b, kind, top, sites in rows:
        span = "0x%04X" % a if a == b else "0x%04X-0x%04X" % (a, b)
        cpu = "$%04X" % T.canon(a)
        print("%-16s %-9s %-62s %-40s %s" % (span, cpu, kind, top, " ".join("$%04X" % s for s in sites[:4]) + (" ..." if len(sites) > 4 else "")))
    if csvp:
        with open(csvp, "w", newline="") as f:
            f.write("file_start,file_end,cpu_start,kind,class,sites\n")
            for a, b, kind, top, sites in rows:
                f.write("0x%04X,0x%04X,$%04X,\"%s\",\"%s\",\"%s\"\n" % (a, b, T.canon(a), kind, top, " ".join("$%04X" % s for s in sites)))
        print("wrote", csvp)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
