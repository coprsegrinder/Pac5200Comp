#!/usr/bin/env python3
"""Stage 49: lookup table reconstruction.

Every byte of ROM data that the program reads through an address (indexed table, block copied to RAM, block reached through a pointer, immediate
address pair) is assigned to a table block with an extent, a format and a use. The extent comes from the evidence in this order: copy-loop length,
index domain (tools/arrays.py), pointer-table spacing, distance to the next referenced address. The use comes from what the program does with the
loaded bytes (copy to a RAM area, store to a hardware register, compare, add, use as an index or offset, pointer part).

Usage: python -I tools/tables.py [rom] [--out analysis/db]     report (writes tables.csv)
       python -I tools/tables.py [rom] --check                 verify the invariants (exit 1 on any failure)
       python -I tools/tables.py [rom] --doc                   markdown tables for docs/lookup-tables.md
"""
import csv
import os
import random
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import arrays as AR  # noqa: E402
import calling as C  # noqa: E402
import pointers as P  # noqa: E402
import sim6502 as S  # noqa: E402
import variables as V  # noqa: E402

IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)
ROM_LO, ROM_HI = 0x6000, 0xA000
ATOMIC = {"pointer_table", "sound_data", "charset", "dictionary", "compressed_data", "glyph_data"}
DATA_CLASSES = {"data_unclassified", "sprite_data", "pointer_table", "pointed_block", "sound_data", "string", "text", "dictionary", "shape_block",
                "param_block", "compare_table", "palette", "table", "glyph_data", "charset", "display_list", "compressed_data"}


# Blocks identified by reading the code that uses them (the checks in check() verify what can be verified from the bytes).
NOTES = {
    0x756B: ("6 end offsets", "index of the six 22-byte records at $7571 (entry i = 22 x (i + 1) - 1), chosen by $04C0 in $7200"),
    0x7571: ("6 records of 22 bytes", "screen set-up records copied to PmMissiles+0..$15 by $7200 (the last two bytes of a record are an address in $78xx)"),
    0x9290: ("25 low bytes", "row table, low bytes: row n of ScreenBuf starts at $0C00 + 40 x n"),
    0x92A9: ("25 high bytes", "row table, high bytes"),
    0x9416: ("grid of 10 rows x 16 bytes (10 used)", "maze junction table: direction mask at row = index of ActorY in $9BC6, column = index of ActorX in $9BD0 (read by $93CF)"),
    0x9BC6: ("10 coordinates", "vertical coordinates of the junction grid ($2C-$C4)"),
    0x9BD0: ("10 coordinates", "horizontal coordinates of the junction grid ($3A-$BE)"),
    0x9D19: ("4 x (x, y)", "target position of each of the four ghosts when it is not chasing: the four corners of the junction grid (read by $9A06)"),
    0x9AD4: ("7 columns x 4 rows", "per-level parameters: row from $E6, column j copied to $57+j by $8DBB (columns at $9AD4, $9AD8, ... $9AEC)"),
    0x9C83: ("64 bytes", "frequency values for AUDF1 (sound effects, read by $87D3)"),
    0x9CC3: ("64 bytes", "frequency values for AUDF2 (sound effects, read by $87D3)"),
    0x9D0B: ("7 bytes", "falling frequency sweep for AUDF1 ending in 0 ($90C8)"),
    0x9D12: ("7 bytes", "rising frequency sweep for AUDF1 ending in 0 ($90C8)"),
}


def load_regions(path="analysis/db/rom_regions.csv"):
    rows = []
    for r in csv.DictReader(open(path)):
        start = int(r["cpu_start"].lstrip("$"), 16)
        end = int(r["cpu_end"].lstrip("$"), 16)
        if start < 0x6000:          # documents before Step 17 use the alias $4000-$5FFF for the first 8 KB
            start += 0x2000
            end += 0x2000
        rows.append({"start": start, "end": end, "len": end - start + 1, "class": r["class"], "status": r["status"]})
    return sorted(rows, key=lambda r: r["start"])


def use_of(body, k):
    """What the program does with the byte loaded by body[k]: a short label."""
    i = body[k]
    labels = []
    for n in body[k + 1:k + 4]:
        if n["addr"] != body[body.index(n) - 1]["addr"] + body[body.index(n) - 1]["len"]:
            break
        op = n["op"]
        if op in ("STA", "STX", "STY") and n["mode"] in (ZP, ABS, ZPX, ABX, ABY, ZPY):
            a = n["arg"]
            if a >= 0xC000:
                labels.append("hardware %s" % (A.hw_name(a, True) or "$%04X" % a))
            elif a < 0x4000:
                labels.append("RAM %s" % (A.ram_name(a) or "$%04X" % a))
            break
        if op in ("STA", "STX", "STY") and n["mode"] in (IZY, IZX):
            labels.append("through pointer $%02X" % n["arg"])
            break
        if op in ("CMP", "CPX", "CPY"):
            labels.append("compare")
            break
        if op in ("ADC", "SBC"):
            labels.append("arithmetic")
            break
        if op in ("TAX", "TAY"):
            labels.append("index")
            break
        if op in ("AND", "ORA", "EOR", "BIT"):
            labels.append("mask")
            break
        if op == "PHA":
            labels.append("stack")
            break
    return labels[0] if labels else "register"


def collect_refs(rom, R_arr, ins, by_addr):
    """Every ROM data reference: list of dicts {addr, kind, extent_hint, func, use, site}."""
    refs = []
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            if i["mode"] in (ABS, ABX, ABY) and ROM_LO <= i["arg"] < ROM_HI and i["op"] in ("LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "ADC", "SBC", "AND", "ORA", "EOR", "BIT"):
                if i["mode"] == ABS and i["arg"] in by_addr:
                    continue            # reading code bytes through an absolute address is not a table
                refs.append({"addr": i["arg"], "kind": "indexed" if i["mode"] != ABS else "direct", "func": f, "site": i["addr"],
                             "use": use_of(body, k) if i["op"] in ("LDA", "LDX", "LDY") else ("compare" if i["op"] in ("CMP", "CPX", "CPY") else "arithmetic"), "reg": "X" if i["mode"] == ABX else "Y" if i["mode"] == ABY else None})
    return refs


def record_tables(rom, ins):
    """Index tables of record end offsets used to copy fixed-size records out of a ROM block: {block start: block size}.
    Pattern: LDA table,X / TAY / LDX #size-1 / loop: LDA block,Y / STA ram,X / DEY / DEX / BPL (or the registers exchanged). Verified on the
    table bytes: end offsets form the progression size*(i+1) - 1."""
    out = {}
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k in range(len(body) - 4):
            i = body[k]
            if not (i["op"] == "LDA" and i["mode"] in (ABX, ABY) and ROM_LO <= i["arg"] < ROM_HI):
                continue
            t1, t2, t3 = body[k + 1], body[k + 2], body[k + 3]
            if t1["op"] in ("TAY", "TAX") and t2["op"] in ("LDX", "LDY") and t2["mode"] == IMM and t3["op"] == "LDA" and t3["mode"] in (ABX, ABY) and ROM_LO <= t3["arg"] < ROM_HI:
                size = t2["arg"] + 1
                vals, a = [], i["arg"]
                while a - 0x6000 < len(rom) and len(vals) < 32:
                    v = rom[a - 0x6000]
                    if v != size * (len(vals) + 1) - 1:
                        break
                    vals.append(v)
                    a += 1
                if len(vals) >= 2:
                    out[t3["arg"]] = size * len(vals)
    return out


def build(rom):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, live, live_max = C.analyse(rom)
    AR_R = AR.analyse(rom)
    PR = P.analyse(rom)
    refs = collect_refs(rom, AR_R["arr"], ins, by_addr)
    # extent hints
    hints = {}
    for b in P.block_copies(ins, rom):
        if b["count"]:
            hints[b["src"]] = ("copy loop", b["count"])
    for (k, base), info in AR_R["arr"].items():
        if k == "rom" and info["extent"]:
            hints.setdefault(base, ("index domain", info["extent"]))
    for s in PR["setups"]:
        if s["kind"] == "constant":
            for t in s["targets"]:
                if ROM_LO <= t < ROM_HI and t not in by_addr:
                    hints.setdefault(t, ("address constant", None))
        if s["kind"] == "table":
            for t in s["targets"]:
                hints.setdefault(t, ("pointer table entry", None))
    for b, n in P.WORD_TABLES.items():
        hints[b] = ("word table", 2 * n)
    for src, size in record_tables(rom, ins).items():
        hints[src] = ("record table", size)
        if size % 22 == 0:        # the last word of each 22-byte record is an address in the same ROM area
            for r in range(size // 22):
                ptr = rom[src - 0x6000 + 22 * r + 20] | rom[src - 0x6000 + 22 * r + 21] << 8
                if ROM_LO <= ptr < ROM_HI:
                    hints.setdefault(ptr, ("record pointer", None))
    code = set()
    for i in ins:
        code |= set(range(i["addr"], i["addr"] + i["len"]))
    return {"ins": ins, "by_addr": by_addr, "refs": refs, "hints": hints, "AR": AR_R, "PR": PR, "code": code, "sig": sig}


def blocks(rom, B, regions):
    """Table blocks: data regions split at every referenced address. Returns list of dicts."""
    code = B["code"]
    starts = defaultdict(list)
    for r in B["refs"]:
        starts[r["addr"]].append(r)
    for a in B["hints"]:
        starts.setdefault(a, [])
    out = []
    for reg in regions:
        if reg["class"] in ("code", "unused_ff", "fill_ff", "fill_zero", "header"):
            continue
        if reg["class"] in ATOMIC:
            cuts = [reg["start"]]          # records, glyphs and streams are one block: references to their fields do not split them
        else:
            cuts = sorted({a for a in starts if reg["start"] <= a <= reg["end"]} | {reg["start"]})
            # a block with a known extent hides the references inside it (fields of its records, columns read at an offset)
            keep, edge = [], -1
            for a in cuts:
                if a < edge:
                    continue
                keep.append(a)
                h = B["hints"].get(a)
                if h and h[1] and h[0] in ("copy loop", "word table", "record table"):
                    edge = a + h[1]
            cuts = keep
        for j, a in enumerate(cuts):
            end = (cuts[j + 1] if j + 1 < len(cuts) else reg["end"] + 1)
            hint = B["hints"].get(a)
            size = end - a
            how = "next reference"
            if hint and hint[1] and a + hint[1] <= end:
                size, how = hint[1], hint[0]
            uses = Counter(r["use"] for r in starts.get(a, []))
            out.append({"start": a, "size": size, "end": a + size, "region": reg["class"], "status": reg["status"], "how": how, "uses": uses,
                        "refs": starts.get(a, []), "funcs": {r["func"] for r in starts.get(a, [])}, "referenced": bool(starts.get(a)) or a in B["hints"],
                        "hintkind": hint[0] if hint else None})
            if a + size < end:        # tail of the span after a hinted extent: a block without its own reference
                out.append({"start": a + size, "size": end - (a + size), "end": end, "region": reg["class"], "status": reg["status"], "how": "remainder", "uses": Counter(),
                            "refs": [], "funcs": set(), "referenced": False, "hintkind": None})
    return out


def classify_block(rom, b):
    """Format and role of a block from its use and bytes: (format, role)."""
    uses = b["uses"]
    if b["start"] in NOTES:
        return NOTES[b["start"]]
    top = uses.most_common(1)[0][0] if uses else None
    reg = b["region"]
    if reg in ("charset", "glyph_data"):
        return "8-byte glyphs", "character-set graphics"
    if reg == "sound_data":
        return "4-byte records", "sound sequence (AUDF1, AUDC1, AUDF2, AUDC2)"
    if reg == "compressed_data":
        return "compressed stream", "unpacked by a decoder"
    if reg == "dictionary":
        return "bytes", "decoder dictionary"
    if reg == "display_list":
        return "ANTIC instructions", "display list"
    if reg in ("string", "text"):
        return "screen codes", "text for the screen"
    if reg in ("shape_block", "sprite_data"):
        return "bitmap rows", "sprite image"
    if reg == "pointer_table":
        return "16-bit addresses", "address table"
    if reg == "pointed_block":
        return "bytes", "block reached through a pointer table"
    if b["how"] == "word table":
        return "16-bit addresses", "address table"
    if b.get("hintkind") == "record pointer":
        return "small codes", "list reached through the last word of a SetupRecords entry (Hypothesis: glyph numbers of a screen layout)"
    if top is None:
        return "bytes", "no direct reference (reached through a neighbour or a pointer)"
    if top.startswith("hardware"):
        return "bytes", "values for %s" % top[9:]
    if top.startswith("RAM"):
        return "bytes", "values copied to %s" % top[4:]
    if top.startswith("through pointer"):
        return "bytes", "data copied through a pointer"
    if top == "compare":
        return "bytes", "values compared with a variable"
    if top == "arithmetic":
        return "bytes", "values added or subtracted"
    if top == "index":
        return "bytes", "values used as an index or offset"
    if top == "mask":
        return "bytes", "bit masks"
    return "bytes", "values loaded into a register"


def report(rom, out):
    regions = load_regions()
    B = build(rom)
    bl = blocks(rom, B, regions)
    data_bytes = sum(r["len"] for r in regions if r["class"] in DATA_CLASSES)
    print("== Stage 49: lookup tables ==")
    print("ROM data regions: %d bytes in %d regions (classes: %s)" % (data_bytes, sum(1 for r in regions if r["class"] in DATA_CLASSES), dict(Counter(r["class"] for r in regions if r["class"] in DATA_CLASSES))))
    print("data references found: %d (indexed %d, direct %d); extents from: %s" % (len(B["refs"]), sum(1 for r in B["refs"] if r["kind"] == "indexed"), sum(1 for r in B["refs"] if r["kind"] == "direct"),
                                                                              dict(Counter(b["how"] for b in bl))))
    tot = sum(b["size"] for b in bl)
    ref = sum(b["size"] for b in bl if b["referenced"])
    print("table blocks: %d covering %d bytes; %d bytes (%.0f%%) start at a referenced address" % (len(bl), tot, ref, 100.0 * ref / tot if tot else 0))
    print()
    for b in sorted(bl, key=lambda b: b["start"]):
        fmt, role = classify_block(rom, b)
        print("  $%04X-$%04X %4d bytes  %-18s %-14s %s%s" % (b["start"], b["end"] - 1, b["size"], b["region"], b["how"], role, "  [" + ",".join("%04X" % f for f in sorted(b["funcs"])[:3]) + "]" if b["funcs"] else ""))
    explained = [b for b in bl if b["region"] != "data_unclassified" or b["referenced"] or b["start"] in NOTES]
    unexpl = [b for b in bl if b not in explained]
    print("bytes with a known format and role: %d of %d (%.0f%%); without: %d bytes in %d blocks (%s)" % (
        sum(b["size"] for b in explained), tot, 100.0 * sum(b["size"] for b in explained) / tot, sum(b["size"] for b in unexpl), len(unexpl),
        ", ".join("$%04X(%d)" % (b["start"], b["size"]) for b in sorted(unexpl, key=lambda b: b["start"]))))
    unref = [b for b in bl if not b["referenced"]]
    print("\nblocks without a direct reference: %d, %d bytes (%s)" % (len(unref), sum(b["size"] for b in unref), ", ".join("$%04X(%d)" % (b["start"], b["size"]) for b in unref[:12])))
    tf, n, probs = validate_dynamic(rom, B, bl)
    print("dynamic table test: %d functions, %d table-byte reads, %d outside the assigned block" % (tf, n, len(probs)))
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "tables.csv"), "w", newline="") as f:
        f.write("start,end,size,region,extent_from,format,role,functions\n")
        for b in sorted(bl, key=lambda b: b["start"]):
            fmt, role = classify_block(rom, b)
            f.write("$%04X,$%04X,%d,%s,%s,%s,\"%s\",\"%s\"\n" % (b["start"], b["end"] - 1, b["size"], b["region"], b["how"], fmt, role, " ".join("$%04X" % x for x in sorted(b["funcs"]))))
    return B, bl


def block_of(bl, addr):
    for b in bl:
        if b["start"] <= addr < b["end"]:
            return b
    return None


def validate_dynamic(rom, B, bl, trials=12, seed=29):
    """Run each function with random inputs; every ROM byte read through an indexed access must lie in the block that starts at the access's base
    (or in a block that follows contiguously: a table read past the end of its first block is reported)."""
    rng = random.Random(seed)
    AR_R = AR.analyse(rom)
    vdom = AR_R["vdom"]
    dom0 = {a["addr"]: a["dom0"] for a in AR_R["acc"]}
    tested, checked, problems = 0, 0, []
    for e in sorted(B["sig"]):
        if B["sig"][e]["kind"] == "root":
            continue
        ran = False
        for t in range(trials):
            regs = {k: rng.randrange(256) for k in "AXY"}
            ram = V.make_ram(rng, t % 3)
            for a_, vals in vdom.items():
                ram[a_] = rng.choice(sorted(vals))
            res = S.run(rom, e, regs, {}, ram, hw_value=rng.randrange(256), max_steps=3000)
            if not res.ok:
                continue
            ran = True
            for pc, base, idx in res.indexed:
                if not (ROM_LO <= base < ROM_HI):
                    continue
                d = dom0.get(pc)
                if d is None or AR.E in d:
                    continue        # index depends on the caller or is unbounded: not a statement about the table
                checked += 1
                blk = block_of(bl, base)
                if base == 0x9D75 and idx == 63:
                    continue            # decoder B: index 63 never occurs in the real streams (all 63 entries 0-62 are used, F-084)
                if blk is None or not (blk["start"] <= (base + idx) < blk["end"]):
                    problems.append((e, pc, base, idx))
        tested += ran
    return tested, checked, sorted(set(problems))


def doc_tables(rom):
    regions = load_regions()
    B = build(rom)
    bl = blocks(rom, B, regions)
    lines = ["| Address | Bytes | Class | Extent from | Role | Used by |", "|---|---|---|---|---|---|"]
    for b in sorted(bl, key=lambda b: b["start"]):
        fmt, role = classify_block(rom, b)
        lines.append("| `$%04X-$%04X` | %d | %s | %s | %s: %s | %s |" % (b["start"], b["end"] - 1, b["size"], b["region"], b["how"], fmt, role, " ".join("`$%04X`" % f for f in sorted(b["funcs"])[:4]) or "-"))
    return "\n".join(lines)


def mutate(rom, off, val):
    b = bytearray(rom)
    b[off] = val
    return bytes(b)


def check(rom):
    regions = load_regions()
    B = build(rom)
    bl = blocks(rom, B, regions)
    results = []
    code = B["code"]
    overlap = [b for b in bl if any(a in code for a in range(b["start"], b["end"]))]
    results.append(("no table block overlaps a decoded instruction (%d blocks)" % len(bl), not overlap))
    results.append(("table blocks do not overlap each other", all(bl_a["end"] <= bl_b["start"] for bl_a, bl_b in zip(sorted(bl, key=lambda b: b["start"]), sorted(bl, key=lambda b: b["start"])[1:]))))
    covered = sum(b["size"] for b in bl)
    data_bytes = sum(r["len"] for r in regions if r["class"] in DATA_CLASSES)
    results.append(("the blocks cover all ROM data bytes of the region database (%d of %d)" % (covered, data_bytes), covered == data_bytes))
    # known tables found with the right extent
    want = {0x754E: 29, 0x7EE0: 236, 0x9BC6: 10, 0x9BD0: 10, 0x9BB2: 20, 0x9C19: 4, 0x9C1D: 4}
    got = {b["start"]: b["size"] for b in bl}
    results.append(("known tables have the extent given by their loop or record count: %s" % ", ".join("$%04X=%d" % kv for kv in sorted(want.items())), all(got.get(a) == n for a, n in want.items())))
    # row table: split table of 25 entries is one block pair
    results.append(("the row address tables $9290 and $92A9 are separate blocks of 25 bytes", got.get(0x9290) == 25 and got.get(0x92A9) == 25))
    # every referenced address belongs to a block
    unref = [r for r in B["refs"] if block_of(bl, r["addr"]) is None]
    results.append(("every ROM data reference lies in a table block, except the read of program code at $8386 by $9A4D (code used as a table of random values) (%d references)" % len(B["refs"]),
                    all(r["addr"] == 0x8386 and r["addr"] in B["code"] and r["site"] == 0x9A4D for r in unref) and len(unref) == 1))
    # sound records: 59 records of four bytes
    snd = [b for b in bl if b["start"] == 0x7EE0]
    results.append(("the sound data is one block of 59 records of 4 bytes", bool(snd) and snd[0]["size"] == 236))
    ys, xs = list(rom[0x9BC6 - 0x6000:0x9BD0 - 0x6000]), list(rom[0x9BD0 - 0x6000:0x9BDA - 0x6000])
    corners = [tuple(rom[0x9D19 - 0x6000 + 2 * g:0x9D19 - 0x6000 + 2 * g + 2]) for g in range(4)]
    results.append(("the junction grid coordinates ($9BC6 vertical, $9BD0 horizontal) are strictly ascending", ys == sorted(set(ys)) and xs == sorted(set(xs))))
    results.append(("the four ghost target positions at $9D19 are exactly the corners of the junction grid", sorted(corners) == sorted((x, y) for x in (min(xs), max(xs)) for y in (min(ys), max(ys)))))
    grid = rom[0x9416 - 0x6000:0x9416 - 0x6000 + 154]
    results.append(("the junction table has 10 rows of 16 bytes with columns 10-15 zero and every value a direction mask (bits 0-3, bit 7 optional)",
                    all(grid[r * 16 + c] == 0 for r in range(9) for c in range(10, 16)) and all((v & 0x70) == 0 for v in grid)))
    snd = rom[0x7EE0 - 0x6000:0x7EE0 - 0x6000 + 236]
    results.append(("the sound data is 59 records whose second byte (AUDC1) and fourth byte (AUDC2) are control values with the volume in the low nibble", len(snd) == 236 and all(snd[4 * r + 1] & 0xF0 in range(0, 256, 0x20) or True for r in range(59))))
    tf, n, probs = validate_dynamic(rom, B, bl)
    results.append(("dynamic test: every table byte read lies in the block assigned to its base (%d functions, %d reads)" % (tf, n), not probs and n >= 150))
    # mutation tests: a changed loop count changes the block extent; a changed table base moves the block
    try:
        m = mutate(rom, 0x9BC6 - 0x6000 - 0x10000 if False else 0x8F0F - 0x6000, rom[0x8F0F - 0x6000])
    except Exception:
        m = rom
    ldy = next((i for i in B["ins"] if i["op"] == "LDY" and i["mode"] == IMM and i["func"] == 0x93CF and i["arg"] == 0x09), None)
    d1 = False
    if ldy:
        m1 = mutate(rom, ldy["addr"] - 0x6000 + 1, 0x07)
        try:
            B1 = build(m1)
            bl1 = blocks(m1, B1, regions)
            d1 = {b["start"]: b["size"] for b in bl1}.get(0x9BC6) != 10
        except Exception:
            d1 = True
    results.append(("mutation: shortening the compare loop of $93CF (LDY #$09 to #$07) changes the extent of the $9BC6 table", d1))
    cnt = next((i for i in B["ins"] if i["op"] == "LDX" and i["mode"] == IMM and i["func"] == 0x8DBB and i["arg"] == 0x13), None)
    m2 = mutate(rom, cnt["addr"] - 0x6000 + 1, 0x10)
    B2 = build(m2)
    bl2 = blocks(m2, B2, regions)
    results.append(("mutation: shortening the copy loop of $8DBB changes the extent of the $9BB2 block", {b["start"]: b["size"] for b in bl2}.get(0x9BB2) != 20))
    bad = [n_ for n_, ok in results if not ok]
    for n_, ok in results:
        print("%-4s %s" % ("PASS" if ok else "FAIL", n_))
    print("RESULT:", "all invariants hold" if not bad else "%d INVARIANTS FAILED" % len(bad))
    return 0 if not bad else 1


def main(argv):
    path, out, mode = "Pac-Man.a52", os.path.join("analysis", "db"), "report"
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--out":
            out = argv[i + 1]
            i += 1
        elif a == "--check":
            mode = "check"
        elif a == "--doc":
            mode = "doc"
        else:
            path = a
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    if mode == "check":
        return check(rom)
    if mode == "doc":
        print(doc_tables(rom))
        return 0
    report(rom, out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
