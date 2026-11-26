#!/usr/bin/env python3
"""Stages 21-23: load the ROM into the project's memory model and build the initial region database.

Writes (local, derived material; the output folder is git-ignored):
  <outdir>/rom_regions.json   memory model + region list (every ROM byte in exactly one region) + summary
  <outdir>/rom_regions.csv    the same regions as a table
Usage:
  python -I tools/build_regions.py [rom] [--out analysis/db]     build
  python -I tools/build_regions.py [rom] --check [--out analysis/db]   verify an existing database against the ROM
Exit code 0 = built/verified, 1 = failure.

Region classes (priority order when evidence overlaps):
  header, code, display_list, charset, text, fill_zero, fill_ff, unused_ff, data_unclassified
"""
import hashlib
import json
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import memory_map as M  # noqa: E402
import trace_opcodes as T  # noqa: E402

MEMORY_MODEL = {
    "rom_file_size": 16384,
    "chips": [
        {"name": "chip A", "file_offsets": [0x0000, 0x1FFF], "cpu_ranges": [[0x4000, 0x5FFF], [0x6000, 0x7FFF]], "note": "mirrored"},
        {"name": "chip B", "file_offsets": [0x2000, 0x3FFF], "cpu_ranges": [[0x8000, 0x9FFF], [0xA000, 0xBFFF]], "note": "mirrored"},
    ],
    "canonical_cpu_start": {"chip A": 0x4000, "chip B": 0x8000},
    "other": {"ram": [0x0000, 0x3FFF], "gtia": [0xC000, 0xC0FF], "antic": [0xD400, 0xD4FF], "pokey": [0xE800, 0xE8FF], "firmware": [0xF800, 0xFFFF]},
    "evidence": "findings F-027, F-029, docs/rom-layout.md",
}

CLASS_ORDER = ["header", "code", "display_list", "charset", "text", "fill_zero", "fill_ff", "unused_ff", "data_unclassified"]


def straight_candidates(rom, covered, minlen=6):
    """Weak heuristic: offsets outside reached code from which a straight-line decode of >= minlen documented
    instructions ends in RTS/RTI/JMP or joins reached code, without illegal opcodes or BRK."""
    out = []
    for i in range(len(rom)):
        if i in covered or rom[i] in (0x00, 0xFF):
            continue
        pc, n, seen, ok = T.canon(i), 0, set(), False
        while n < 400:
            o = T.cpu_to_offset(pc)
            if o is None:
                break
            if n > 0 and o in covered:
                ok = True
                break
            if o in seen:
                ok = True
                break
            seen.add(o)
            op = rom[o]
            if op not in T.OPS or T.OPS[op][0] == "BRK":
                break
            name, mode = T.OPS[op]
            ln = T.LEN[mode]
            n += 1
            arg = int.from_bytes(rom[o + 1:o + ln], "little") if ln > 1 else 0
            if name == "JMP" and mode == T.ABS:
                pc = arg
                ok = n >= minlen
                if ok:
                    break
                continue
            if name in ("RTS", "RTI", "JMP"):
                ok = True
                break
            pc += ln
        if ok and n >= minlen:
            out.append((i, n))
    return out


def build(rom):
    insns, problems, notes, seeds = T.full_trace(rom)
    offs = sorted(insns)
    cls, why, status = {}, {}, {}

    def mark(k, c, w, s):
        if k not in cls:
            cls[k], why[k], status[k] = c, w, s

    for k in range(0x3FE8, 0x4000):
        mark(k, "header", "cartridge header: title, year, entry vector (F-028)", "confirmed")
    covered = set()
    for a, b, c in T.spans(insns):
        for k in range(a, b):
            covered.add(k)
            mark(k, "code", "reached by recursive-descent tracing (F-034, F-049)", "confirmed")
    # display lists in ROM and the RAM-list template
    copies = M.find_copies(rom, insns, offs)
    for site, addr in M.find_display_list_pairs(rom, insns, offs):
        off = T.cpu_to_offset(addr)
        if off is not None:
            _, n = M.decode_display_list(rom, addr)
            for k in range(off, off + n):
                mark(k, "display_list", "display list $%04X selected at $%04X (F-071)" % (addr, site), "confirmed")
        else:
            for (s, d) in copies:
                if d == addr and 0x4000 <= s < 0xC000:
                    _, n = M.decode_display_list(rom, s)
                    o2 = T.cpu_to_offset(s)
                    for k in range(o2, o2 + n):
                        mark(k, "display_list", "template for RAM display list $%04X, copied by loop at $%04X (F-071)" % (addr, copies[(s, d)][0]), "confirmed")
    # character set used through CHBASE=$7C (immediate store seen in reached code)
    for k in range(0x1C00, 0x2000):
        mark(k, "charset", "1 KB character set, CHBASE=$7C stored at $5521 (F-070)", "confirmed")
    for k in range(0x3DB4, 0x3F59):
        mark(k, "text", "message block: screen-code text and parameter bytes copied to screens (F-050, F-073)", "confirmed")
    for k in range(0x0000, 0x1000):
        mark(k, "unused_ff", "never programmed (FF), F-030", "confirmed")
    # fills: runs >= 16 identical 00/FF bytes not otherwise classified
    i = 0
    while i < len(rom):
        if i not in cls and rom[i] in (0x00, 0xFF):
            j = i
            while j < len(rom) and j not in cls and rom[j] == rom[i]:
                j += 1
            if j - i >= 16:
                for k in range(i, j):
                    mark(k, "fill_zero" if rom[i] == 0 else "fill_ff", "run of %d bytes of $%02X (F-052)" % (j - i, rom[i]), "confirmed")
            i = j
        else:
            i += 1
    # remaining bytes: unclassified data (referenced read addresses recorded)
    refs = {}
    for off in offs:
        pc, op, ln = insns[off]
        name, mode = T.OPS[op]
        if ln == 3 and name not in ("JMP", "JSR") and mode in (T.ABS, T.ABX, T.ABY):
            o = T.cpu_to_offset(int.from_bytes(rom[off + 1:off + 3], "little"))
            if o is not None and o not in covered:
                refs[o] = refs.get(o, 0) + 1
    for k in range(len(rom)):
        mark(k, "data_unclassified", "not reached as code and not matched by any known structure", "unknown")

    # merge into regions
    regions, a = [], 0
    for k in range(1, len(rom) + 1):
        if k == len(rom) or cls[k] != cls[a] or why[k] != why[a]:
            c = cls[a]
            ev = why[a]
            reg = {"start": a, "end": k - 1, "length": k - a, "class": c, "status": status[a], "evidence": ev,
                   "cpu_start": T.canon(a), "cpu_end": T.canon(k - 1)}
            if c == "data_unclassified":
                reg["referenced_read_addresses"] = sorted(o for o in refs if a <= o < k)
            regions.append(reg)
            a = k
    cands = straight_candidates(rom, covered)
    summary = {c: sum(r["length"] for r in regions if r["class"] == c) for c in CLASS_ORDER}
    return {
        "rom_sha256": hashlib.sha256(rom).hexdigest().upper(),
        "memory_model": MEMORY_MODEL,
        "entry_vector": seeds[0],
        "trace_seeds": seeds,
        "instructions_reached": len(insns),
        "summary_bytes": summary,
        "weak_unreached_code_candidates": {"count_offsets": len(cands), "first_offsets": [hex(o) for o, _ in cands[:12]],
                                          "note": "straight-line plausibility only; none confirmed as code"},
        "regions": regions,
    }, insns


def check(rom, db):
    errors = []
    if db["rom_sha256"] != hashlib.sha256(rom).hexdigest().upper():
        errors.append("database was built from a different ROM")
    prev = 0
    for r in db["regions"]:
        if r["start"] != prev:
            errors.append("gap or overlap at 0x%04X" % r["start"])
        if r["length"] != r["end"] - r["start"] + 1:
            errors.append("bad length at 0x%04X" % r["start"])
        prev = r["end"] + 1
        data = rom[r["start"]:r["end"] + 1]
        if r["class"] in ("fill_zero", "unused_ff", "fill_ff") and len(set(data)) != 1:
            errors.append("fill region 0x%04X contains mixed bytes" % r["start"])
        if r["class"] == "fill_zero" and data[0] != 0:
            errors.append("fill_zero not zero at 0x%04X" % r["start"])
        if r["class"] in ("fill_ff", "unused_ff") and data[0] != 0xFF:
            errors.append("fill_ff not FF at 0x%04X" % r["start"])
    if prev != len(rom):
        errors.append("regions end at 0x%04X, not at the end of the file" % prev)
    if sum(db["summary_bytes"].values()) != len(rom):
        errors.append("summary does not add up")
    fresh, _ = build(rom)
    if fresh["regions"] != db["regions"]:
        errors.append("database differs from a fresh build (stale)")
    return errors


def main(argv):
    path, out, do_check = "Pac-Man.a52", os.path.join("analysis", "db"), False
    i = 0
    while i < len(argv):
        if argv[i] == "--out":
            out = argv[i + 1]
            i += 1
        elif argv[i] == "--check":
            do_check = True
        else:
            path = argv[i]
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    jpath = os.path.join(out, "rom_regions.json")
    if do_check:
        db = json.load(open(jpath))
        errs = check(rom, db)
        for e in errs:
            print("FAIL", e)
        print("RESULT:", "database verified (%d regions)" % len(db["regions"]) if not errs else "DATABASE INVALID")
        return 0 if not errs else 1
    db, insns = build(rom)
    os.makedirs(out, exist_ok=True)
    json.dump(db, open(jpath, "w"), indent=1)
    with open(os.path.join(out, "rom_regions.csv"), "w", newline="") as f:
        f.write("start,end,length,cpu_start,cpu_end,class,status,evidence\n")
        for r in db["regions"]:
            f.write("0x%04X,0x%04X,%d,$%04X,$%04X,%s,%s,\"%s\"\n" % (r["start"], r["end"], r["length"], r["cpu_start"], r["cpu_end"], r["class"], r["status"], r["evidence"]))
    print("wrote", jpath, "and rom_regions.csv: %d regions" % len(db["regions"]))
    for c in CLASS_ORDER:
        n = db["summary_bytes"][c]
        print("  %-18s %5d bytes (%4.1f%%), %d regions" % (c, n, 100.0 * n / len(rom), sum(1 for r in db["regions"] if r["class"] == c)))
    print("weak unreached-code candidates (offsets):", db["weak_unreached_code_candidates"]["count_offsets"])
    errs = check(rom, db)
    print("RESULT:", "built and self-checked" if not errs else "SELF-CHECK FAILED: %s" % errs)
    return 0 if not errs else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
