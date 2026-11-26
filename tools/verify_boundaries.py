#!/usr/bin/env python3
"""Stage 28: independent verification of the instruction boundaries in the code regions.

Checks (each prints PASS/FAIL; exit code 0 only if all pass):
  1  partition      every byte of every code region belongs to exactly one instruction; no illegal opcode, no BRK
  2  da65           cc65's disassembler (independent decoder) produces the same addresses, lengths and bytes for every instruction
  3  targets        every branch, JMP and JSR target in cartridge space is the first byte of an instruction in a code region
  4  flow           every code region ends with a flow terminator (JMP/RTS/RTI), and every instruction is followed by another
                    instruction unless it ends flow (execution cannot fall into data)
  5  operands       every absolute operand lies in RAM, the program window, GTIA, ANTIC, POKEY or the firmware area; no write into
                    the program window or the firmware area; unused hardware register offsets are reported
  6  entry points   the entry vector and all handler addresses are instruction starts
Usage: python -I tools/verify_boundaries.py [rom] [--db path/to/rom_regions.json]   (default: build the database from the ROM)
"""
import json
import os
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import build_regions as B  # noqa: E402
import trace_opcodes as T  # noqa: E402

BASE = 0x6000
FLOW_END = {"JMP", "RTS", "RTI"}
WRITES = {"STA", "STX", "STY", "INC", "DEC", "ASL", "LSR", "ROL", "ROR"}
UNUSED_HW = {  # offsets documented as unused in the cc65 headers (GTIA read side $14-$1E, ANTIC $06/$08, POKEY $0C/$0B-$0C/$0D read)
    "GTIA": set(range(0x15, 0x1F)), "ANTIC": {0x06, 0x08}, "POKEY": {0x0C}}


def main(path, dbpath=None):
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    db = json.load(open(dbpath)) if dbpath else B.build(rom)[0]
    code = [r for r in db["regions"] if r["class"] == "code"]
    results = []

    def check(n, name, ok, detail=""):
        results.append(ok)
        print("%-4s check %d %-12s %s" % ("PASS" if ok else "FAIL", n, name, detail))

    # ---- 1 partition
    inst = {}  # file offset -> (length, opcode)
    problems = []
    for r in code:
        o = r["start"]
        while o <= r["end"]:
            op = rom[o]
            if op not in T.OPS:
                problems.append("illegal opcode %02X at 0x%04X" % (op, o))
                break
            if T.OPS[op][0] == "BRK":
                problems.append("BRK at 0x%04X" % o)
            ln = T.LEN[T.OPS[op][1]]
            inst[o] = (ln, op)
            o += ln
        if o != r["end"] + 1:
            problems.append("region 0x%04X does not end on an instruction boundary" % r["start"])
    covered = {}
    for o, (ln, _) in inst.items():
        for k in range(o, o + ln):
            if k in covered:
                problems.append("byte 0x%04X in two instructions" % k)
            covered[k] = o
    in_regions = sum(r["length"] for r in code)
    if len(covered) != in_regions:
        problems.append("covered bytes %d != region bytes %d" % (len(covered), in_regions))
    check(1, "partition", not problems, "%d instructions, %d bytes in %d regions %s" % (len(inst), in_regions, len(code), problems[:3] or ""))

    # ---- 2 da65
    da65 = os.path.join(ROOT, "tools", "external", "cc65", "bin", "da65.exe")
    mism = []
    if not os.path.exists(da65):
        check(2, "da65", False, "da65 not installed")
    else:
        total = 0
        with tempfile.TemporaryDirectory() as d:
            rp = os.path.join(d, "rom.bin")
            open(rp, "wb").write(rom)
            for r in code:
                inf = os.path.join(d, "r.inf")
                open(inf, "w").write('GLOBAL { INPUTOFFS %d; INPUTSIZE %d; STARTADDR $%04X; CPU "6502"; COMMENTS 3; };\n' % (r["start"], r["length"], BASE + r["start"]))
                out = os.path.join(d, "r.s")
                subprocess.run([da65, "-i", inf, rp, "-o", out], capture_output=True)
                theirs = {}
                for line in open(out).read().split("\n"):
                    m = re.search(r";\s+([0-9A-F]{4})\s+((?:[0-9A-F]{2}\s?)+)\s*$", line)
                    if m and re.match(r"^(?:[A-Za-z0-9_]+:\s+|\s{8})[a-z]{3}\b", line):
                        theirs[int(m.group(1), 16) - BASE] = bytes.fromhex(m.group(2).replace(" ", ""))
                mine = {o: rom[o:o + ln] for o, (ln, _) in inst.items() if r["start"] <= o <= r["end"]}
                total += len(mine)
                if mine != theirs:
                    diff = sorted(set(mine) ^ set(theirs))[:3] or [o for o in mine if mine[o] != theirs.get(o)][:3]
                    mism.append("region 0x%04X: %d vs %d instructions, e.g. 0x%04X" % (r["start"], len(mine), len(theirs), diff[0] if diff else -1))
        check(2, "da65", not mism, "%d instructions compared address by address (address and bytes) %s" % (total, mism[:2] or ""))

    # ---- 3 targets
    bad = []
    ntargets = 0
    for o, (ln, op) in inst.items():
        name, mode = T.OPS[op]
        arg = int.from_bytes(rom[o + 1:o + ln], "little") if ln > 1 else 0
        tgt = None
        if mode == T.REL:
            tgt = (BASE + o + 2 + (arg - 256 if arg >= 128 else arg)) & 0xFFFF
        elif name in ("JMP", "JSR") and mode == T.ABS:
            tgt = arg
        if tgt is None:
            continue
        ntargets += 1
        t_off = tgt - BASE
        if tgt < BASE or tgt >= BASE + 0x4000:
            bad.append("$%04X -> $%04X outside the program window" % (BASE + o, tgt))
        elif t_off not in inst:
            bad.append("$%04X -> $%04X is not an instruction start" % (BASE + o, tgt))
    check(3, "targets", not bad, "%d branch/jump/call targets %s" % (ntargets, bad[:3] or "all on instruction starts"))

    # ---- 4 flow
    bad = []
    for r in code:
        last = max(o for o in inst if r["start"] <= o <= r["end"])
        if T.OPS[inst[last][1]][0] not in FLOW_END:
            bad.append("region 0x%04X ends with %s" % (r["start"], T.OPS[inst[last][1]][0]))
    nfall = 0
    for o, (ln, op) in inst.items():
        if T.OPS[op][0] not in FLOW_END and (o + ln) not in inst:
            bad.append("instruction at $%04X falls into non-code" % (BASE + o))
        nfall += 1
    check(4, "flow", not bad, "%d instructions examined %s" % (nfall, bad[:3] or "(no instruction falls through into data; every region ends in JMP/RTS/RTI)"))

    # ---- 5 operands
    bad, unused = [], []
    counts = {"RAM": 0, "program window": 0, "GTIA": 0, "ANTIC": 0, "POKEY": 0, "firmware": 0}
    for o, (ln, op) in inst.items():
        name, mode = T.OPS[op]
        if ln != 3 or name in ("JMP", "JSR") or mode not in (T.ABS, T.ABX, T.ABY):
            continue
        a = int.from_bytes(rom[o + 1:o + 3], "little")
        pc = BASE + o
        if a < 0x4000:
            counts["RAM"] += 1
        elif BASE <= a < BASE + 0x4000:
            counts["program window"] += 1
            if name in WRITES:
                bad.append("$%04X writes into the program window ($%04X)" % (pc, a))
        elif 0xC000 <= a <= 0xC0FF:
            counts["GTIA"] += 1
            if (a & 0x1F) in UNUSED_HW["GTIA"] and name not in WRITES:
                unused.append("$%04X reads GTIA+$%02X" % (pc, a & 0x1F))
        elif 0xD400 <= a <= 0xD4FF:
            counts["ANTIC"] += 1
            if (a & 0xF) in UNUSED_HW["ANTIC"]:
                unused.append("$%04X ANTIC+$%X" % (pc, a & 0xF))
        elif 0xE800 <= a <= 0xE8FF:
            counts["POKEY"] += 1
            if (a & 0xF) in UNUSED_HW["POKEY"]:
                unused.append("$%04X POKEY+$%X" % (pc, a & 0xF))
        elif a >= 0xF800:
            counts["firmware"] += 1
            if name in WRITES:
                bad.append("$%04X writes into the firmware area" % pc)
        else:
            bad.append("$%04X uses address $%04X outside the known map" % (pc, a))
    check(5, "operands", not bad, "absolute operands by area: %s %s" % (counts, bad[:3] or ""))
    print("     unused/undocumented hardware register offsets referenced (information): %s" % (unused or "none"))

    # ---- 6 entry points
    entry = db["entry_vector"]
    handlers = [s for s in db["trace_seeds"]]
    bad = ["$%04X" % s for s in handlers if (s if s >= BASE and s < BASE + 0x4000 else s + (0x2000 if s < BASE else -0x2000)) - BASE not in inst]
    check(6, "entry points", not bad, "entry $%04X and %d handler seeds %s" % (entry, len(handlers) - 1, bad or "are all instruction starts"))
    print("RESULT:", "ALL CHECKS PASS" if all(results) else "SOME CHECKS FAILED")
    return 0 if all(results) else 1


if __name__ == "__main__":
    args = sys.argv[1:]
    dbp = None
    if "--db" in args:
        k = args.index("--db")
        dbp = args[k + 1]
        del args[k:k + 2]
    sys.exit(main(args[0] if args else "Pac-Man.a52", dbp))
