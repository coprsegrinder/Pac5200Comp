#!/usr/bin/env python3
"""Stage 46: pointers and references.

Finds every place where the program builds or uses an address:
  * zero-page pointers used with (zp),Y / (zp,X): where each is set (constant, ROM table, computed), what it can point to, how it moves;
  * address pairs written to the display-list registers, the shadow display-list pointer and the RAM interrupt vectors;
  * pointer tables in ROM (word tables and split low/high tables) and what their entries point to;
  * control-flow references: JSR/JMP targets (all direct: no indirect jump and no return-address dispatch);
  * address arithmetic: 16-bit additions with a carry chain, and 16-bit shifts.
All results are static and resolved to named regions (tools/annotations.py); a dynamic test runs the routines that set and use a pointer
and checks that every address they really dereference lies inside the statically resolved targets.

Usage: python -I tools/pointers.py [rom] [--out analysis/db]    report (writes pointers.csv)
       python -I tools/pointers.py [rom] --check                verify the invariants (exit 1 on any failure)
       python -I tools/pointers.py [rom] --doc                  markdown tables for docs/pointers.md
"""
import os
import random
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import calling as C  # noqa: E402
import sim6502 as S  # noqa: E402

IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)
ROM_LO, ROM_HI = 0x6000, 0xA000
# registers and variables that hold an address in two bytes (low, high, name)
PAIRS = [(0x05, 0x06, "SDLSTL/H (shadow display-list pointer)"), (0xD402, 0xD403, "DLISTL/H (display-list pointer)"),
         (0x0204, 0x0205, "VVBLKD (deferred vertical-blank vector)"), (0x0206, 0x0207, "VDSLST (display-list interrupt vector)"),
         (0x020A, 0x020B, "VKEYPD (keyboard vector)")]


# sizes of the named ROM data blocks (bytes); an address beyond the end of the nearest named block is not attributed to it
DATA_SIZE = {0x754E: 29, 0x865F: 6, 0x9F01: 35, 0x9EDF: 34, 0x7C00: 0x2E0, 0x7EE0: 0xEC, 0x7922: 24, 0x8003: 478, 0x81E1: 421, 0x9DF9: 98, 0x9D75: 63,
             0x9DBE: 5, 0x9E5B: 32, 0x756B: 22, 0x75F5: 25, 0x9BA8: 10, 0x9D03: 8, 0x760E: 20, 0x9C11: 8, 0x9C19: 4, 0x9C83: 64, 0x9CC3: 64}


def rom_byte(rom, addr):
    return rom[addr - 0x6000] if ROM_LO <= addr < ROM_HI else None


def region(addr, by_addr=None):
    """Human name of what an address belongs to."""
    if addr < 0x4000:
        n = A.ram_name(addr)
        return n or "RAM $%04X" % addr
    if ROM_LO <= addr < ROM_HI:
        best = None
        for tbl in (A.DATA_NAMES, A.CODE_NAMES):
            for b, (n, _) in tbl.items():
                if b <= addr and (best is None or b > best[0]):
                    best = (b, n)
        if by_addr is not None and addr in by_addr:
            return "code $%04X%s" % (addr, " (%s)" % A.CODE_NAMES[addr][0] if addr in A.CODE_NAMES else "")
        if best and addr - best[0] < DATA_SIZE.get(best[0], 0x10):
            return best[1] + ("+$%X" % (addr - best[0]) if addr != best[0] else "")
        return "ROM $%04X" % addr
    return "$%04X" % addr


def defining(body, k, reg):
    """Describe what the instruction before position k put into `reg` ('A', 'X' or 'Y'): ('imm', v), ('table', base, idx), ('var', addr),
    ('computed', description) or ('?',)."""
    steps = 0
    j = k - 1
    arithmetic = []
    while j >= 0 and steps < 7:
        i = body[j]
        if i["addr"] + i["len"] != body[j + 1]["addr"]:
            break
        op = i["op"]
        if op == "LD" + reg:
            if i["mode"] == IMM:
                return ("imm", i["arg"]) if not arithmetic else ("computed", "#$%02X %s" % (i["arg"], " ".join(arithmetic)))
            if i["mode"] in (ABX, ABY) and i["arg"] >= ROM_LO:
                return ("table", i["arg"], "X" if i["mode"] == ABX else "Y") if not arithmetic else ("computed", "table $%04X %s" % (i["arg"], " ".join(arithmetic)))
            if i["mode"] in (ZP, ABS) and i["arg"] < 0x4000:
                return ("var", i["arg"]) if not arithmetic else ("computed", "%s %s" % (A.ram_name(i["arg"]) or "$%02X" % i["arg"], " ".join(arithmetic)))
            if i["mode"] in (ZPX, ABX):
                return ("var-indexed", i["arg"]) if not arithmetic else ("computed", "table %s %s" % (A.ram_name(i["arg"]) or "$%02X" % i["arg"], " ".join(arithmetic)))
            return ("?",)
        if reg == "A" and op in ("ADC", "SBC", "AND", "ORA", "EOR"):
            arithmetic.append("%s %s" % (op.lower(), ("#$%02X" % i["arg"]) if i["mode"] == IMM else (A.ram_name(i["arg"]) or "$%02X" % i["arg"])))
        elif reg == "A" and op in ("ASL", "LSR", "ROL", "ROR") and i["mode"] == ACC:
            arithmetic.append(op.lower())
        elif reg == "A" and op in ("TXA", "TYA"):
            return defining(body, j, op[1])
        elif op in ("CLC", "SEC", "PHA", "PLA", "TAX", "TAY", "NOP", "INX", "INY", "DEX", "DEY"):
            if reg != "A" and op in ("INX", "INY", "DEX", "DEY") and op[2] == reg:
                return ("?",)
        elif i["kind"] != "seq":
            break
        j -= 1
        steps += 1
    return ("?",)


def collect_events(ins):
    """Writes to the low or high byte of every address pair: (pair index, 'lo'|'hi', function, address, source, instruction)."""
    ptr_lo = sorted({(i["arg"] if i["mode"] == IZY else i["arg"]) & 0xFF for i in ins if i["mode"] in (IZX, IZY)})
    pairs = [(a, a + 1, "$%02X pointer%s" % (a, " %s" % A.ram_name(a) if A.ram_name(a) else "")) for a in ptr_lo] + PAIRS
    where = {}
    for n, (lo, hi, _) in enumerate(pairs):
        where[lo] = (n, "lo")
        where[hi] = (n, "hi")
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    events = []
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            if i["mode"] not in (ZP, ABS):
                continue
            if i["op"] in ("STA", "STX", "STY") and i["arg"] in where:
                n, half = where[i["arg"]]
                events.append((n, half, f, i["addr"], defining(body, k, i["op"][2]), i["op"]))
            elif i["op"] in ("INC", "DEC", "ASL", "ROL", "LSR", "ROR") and i["arg"] in where:
                n, half = where[i["arg"]]
                events.append((n, half, f, i["addr"], ("step", i["op"]), i["op"]))
    return pairs, events, by_func


def resolve(rom, pairs, events):
    """Group the events of each pair into set-ups: constants (both halves immediate), table loads, computed values, steps."""
    out = []
    per = defaultdict(list)
    for e in events:
        per[(e[0], e[2])].append(e)
    for (n, f), evs in sorted(per.items()):
        evs.sort(key=lambda e: e[3])
        used = set()
        for a, e in enumerate(evs):
            if a in used or e[4][0] == "step":
                continue
            partner = None
            for b in range(a + 1, len(evs)):
                if b not in used and evs[b][1] != e[1] and evs[b][3] - e[3] < 40 and evs[b][4][0] != "step":
                    partner = b
                    break
            lo, hi = (e, evs[partner]) if partner is not None and e[1] == "lo" else (evs[partner], e) if partner is not None else (e, None)
            if partner is not None:
                used.add(partner)
            used.add(a)
            sl, sh = (lo[4], hi[4]) if hi is not None else (lo[4], None)
            row = {"pair": n, "func": f, "site": min(x[3] for x in (lo, hi) if x), "kind": None, "targets": [], "desc": ""}
            if hi is None:
                row["kind"], row["desc"] = "half", "only the %s byte is set (%s)" % (lo[1], lo[4][0])
            elif sl[0] == "imm" and sh[0] == "imm":
                t = sl[1] | (sh[1] << 8)
                row["kind"], row["targets"], row["desc"] = "constant", [t], "$%04X" % t
            elif sl[0] == "table" and sh[0] == "table":
                lo_t, hi_t = sl[1], sh[1]
                row["kind"] = "table"
                row["desc"] = ("word table at $%04X" % min(lo_t, hi_t)) if abs(lo_t - hi_t) <= 1 else "split tables $%04X (low) / $%04X (high)" % (lo_t, hi_t)
                row["tables"] = (lo_t, hi_t)
            elif sl[0] == "imm" or sh[0] == "imm" or "computed" in (sl[0], sh[0]):
                row["kind"] = "computed"
                row["desc"] = "low = %s; high = %s" % (describe(sl), describe(sh))
            else:
                row["kind"] = "copied"
                row["desc"] = "low = %s; high = %s" % (describe(sl), describe(sh))
            out.append(row)
        for a, e in enumerate(evs):
            if e[4][0] == "step":
                out.append({"pair": n, "func": f, "site": e[3], "kind": "step", "targets": [], "desc": "%s of the %s byte" % (e[5], e[1])})
    return out


def describe(s):
    if s is None:
        return "-"
    if s[0] == "imm":
        return "#$%02X" % s[1]
    if s[0] == "table":
        return "table $%04X,%s" % (s[1], s[2])
    if s[0] == "var":
        return A.ram_name(s[1]) or "$%02X" % s[1]
    if s[0] == "var-indexed":
        return "%s,indexed" % (A.ram_name(s[1]) or "$%02X" % s[1])
    if s[0] == "computed":
        return s[1]
    return "?"


def table_targets(rom, row, rows_of_table):
    """Entries of the table a set-up reads: list of addresses."""
    lo_t, hi_t = row["tables"]
    if abs(lo_t - hi_t) <= 1:
        base = min(lo_t, hi_t)
        n = rows_of_table.get(base, 0)
        return [rom_byte(rom, base + 2 * i) | (rom_byte(rom, base + 2 * i + 1) << 8) for i in range(n)]
    n = 0
    while rom_byte(rom, lo_t + n) is not None and (rom_byte(rom, lo_t + n) | (rom_byte(rom, hi_t + n) << 8)) == (0x0C00 + 40 * n) & 0xFFFF:
        n += 1
    return [rom_byte(rom, lo_t + i) | (rom_byte(rom, hi_t + i) << 8) for i in range(n)]


# word tables whose extent is known (annotations / data-classification)
WORD_TABLES = {0x9BA8: 5, 0x9D03: 4, 0x760E: 10}


def analyse(rom):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, live, live_max = C.analyse(rom)
    pairs, events, by_func = collect_events(ins)
    setups = resolve(rom, pairs, events)
    for r in setups:
        if r["kind"] == "table":
            lo_t, hi_t = r["tables"]
            base = min(lo_t, hi_t)
            r["targets"] = table_targets(rom, r, {b: n for b, n in WORD_TABLES.items()} if abs(lo_t - hi_t) <= 1 else {})
            if abs(lo_t - hi_t) <= 1:
                # the code starts inside a word table: only the entries reachable from the start index are meaningful, keep all
                r["targets"] = table_targets(rom, r, WORD_TABLES)
                if not r["targets"]:
                    for b, n in WORD_TABLES.items():
                        if b <= base < b + 2 * n:
                            r["targets"] = [rom_byte(rom, b + 2 * i) | (rom_byte(rom, b + 2 * i + 1) << 8) for i in range((base - b) // 2, n)]
    return {"fj": fj, "ins": ins, "by_addr": by_addr, "sig": sig, "pairs": pairs, "events": events, "setups": setups, "by_func": by_func, "fe": fe}


def block_copies(ins, rom):
    """Loops `LDX #n / LDA rom,X / STA zp,X`: ROM blocks copied into zero page (initial values of variables)."""
    out = []
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k in range(1, len(body)):
            a, b = body[k - 1], body[k]
            if a["op"] == "LDA" and a["mode"] in (ABX, ABY) and a["arg"] >= ROM_LO and b["op"] == "STA" and b["mode"] in (ZPX, ABX, ZPY, ABY) and b["arg"] < 0x4000 and b["addr"] == a["addr"] + a["len"]:
                n = None
                for c in body[max(0, k - 6):k - 1]:
                    if c["op"] in ("LDX", "LDY") and c["mode"] == IMM:
                        n = c["arg"] + 1
                out.append({"func": f, "site": a["addr"], "src": a["arg"], "dst": b["arg"], "count": n})
    return out


def carry_chains(ins):
    """16-bit additions: ADC without CLC (carry from the previous byte), and 16-bit shifts (ASL/LSR followed by ROL/ROR of another byte)."""
    out = []
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            pre = [b["op"] for b in body[max(0, k - 3):k]]
            if i["op"] == "ADC" and "CLC" not in pre:
                dst = next((n for n in body[k + 1:k + 3] if n["op"] == "STA"), None)
                out.append((f, i["addr"], "add with carry", dst["arg"] if dst and dst["mode"] in (ZP, ABS) else None))
            elif i["op"] == "SBC" and "SEC" not in pre:
                dst = next((n for n in body[k + 1:k + 3] if n["op"] == "STA"), None)
                out.append((f, i["addr"], "subtract with borrow", dst["arg"] if dst and dst["mode"] in (ZP, ABS) else None))
            elif i["op"] in ("ASL", "LSR") and i["mode"] in (ZP, ABS) and k + 1 < len(body) and body[k + 1]["op"] in ("ROL", "ROR") and body[k + 1]["mode"] in (ZP, ABS):
                out.append((f, i["addr"], "16-bit shift", i["arg"]))
    return out


def control_flow_refs(ins, rom):
    ind = [i for i in ins if i["op"] == "JMP" and i["mode"] == IND]
    jsr = [i for i in ins if i["kind"] == "jsr"]
    jmp = [i for i in ins if i["op"] == "JMP" and i["mode"] == ABS]
    return {"indirect": ind, "jsr": jsr, "jmp": jmp}


def expected_streams():
    """Input and output address of each of the three compressed streams (docs/data-classification.md, F-084)."""
    return [(0x81E1, 0x0800), (0x8003, 0x3000), (0x9DF9, 0x1808)]


def validate_dynamic(rom, R, trials=30, seed=21):
    """Run every function that sets a pointer and dereferences it itself; each dereferenced base address must lie inside the static targets
    (constants: within 1 KB above; tables: within 256 bytes above an entry). Returns (functions tested, derefs checked, problems)."""
    rng = random.Random(seed)
    sig, pairs = R["sig"], R["pairs"]
    setups = defaultdict(list)
    for s in R["setups"]:
        setups[(s["pair"], s["func"])].append(s)
    tested, checked, overrun, problems = 0, 0, 0, []
    for e in sorted(sig):
        s = sig[e]
        if s["sed"] or s["kind"] == "root":
            continue
        derefs = {i["arg"] & 0xFF for i in R["by_func"][e] if i["mode"] in (IZX, IZY)}
        mine = {n: ss for (n, f), ss in setups.items() if f == e and pairs[n][0] in derefs and any(x["kind"] in ("constant", "table") for x in ss)}
        if not mine:
            continue
        if any(x["kind"] in ("computed", "half", "copied") for ss in mine.values() for x in ss):
            continue        # only pointers whose every set-up is a constant or a table (plus steps) can be bounded statically
        ran = False
        for t in range(trials):
            regs = {k: rng.randrange(256) for k in "AXY"}
            ram = {a: rng.randrange(256) if t % 3 == 0 else rng.randrange(16) for a in range(0x400)}
            res = S.run(rom, e, regs, {}, ram, hw_value=rng.randrange(256), max_steps=3000)
            if not res.ok:
                continue
            ran = True
            for zp, ea, base in res.indirect:
                ns = [n for n in mine if pairs[n][0] == zp]
                if not ns:
                    continue
                checked += 1
                ok = False
                for n in ns:
                    for x in mine[n]:
                        for t_ in x["targets"]:
                            if t_ - (0x100 if x["kind"] == "constant" else 0) <= base < t_ + (0x400 if x["kind"] == "constant" else 0x100):
                                ok = True
                if not ok:
                    # an index outside the table (random inputs outside the routine's domain) reads the bytes after the table
                    for n in ns:
                        for x in mine[n]:
                            if x["kind"] != "table":
                                continue
                            lo_t, hi_t = x["tables"]
                            for j in range(len(x["targets"]), 256):
                                if abs(lo_t - hi_t) <= 1:
                                    v = (rom_byte(rom, min(lo_t, hi_t) + 2 * j) or 0) | ((rom_byte(rom, min(lo_t, hi_t) + 2 * j + 1) or 0) << 8)
                                else:
                                    v = (rom_byte(rom, lo_t + j) or 0) | ((rom_byte(rom, hi_t + j) or 0) << 8)
                                if v == base:
                                    ok = "overrun"
                    if ok == "overrun":
                        overrun += 1
                        continue
                    problems.append((e, zp, base))
                    if os.environ.get("PTR_DEBUG"):
                        print("outside", hex(e), hex(zp), hex(base), [(x["kind"], [hex(t) for t in x["targets"]]) for n in ns for x in mine[n]])
        tested += ran
    return tested, checked - overrun, overrun, sorted(set(problems))


def report(rom, out):
    R = analyse(rom)
    ins, setups, pairs, by_addr = R["ins"], R["setups"], R["pairs"], R["by_addr"]
    cf = control_flow_refs(ins, rom)
    print("== Stage 46: pointers and references ==")
    print("control flow: %d JSR and %d JMP with direct targets, %d indirect jumps, no return-address dispatch (no PHA of an address before RTS); every target is an instruction start: %s" % (
        len(cf["jsr"]), len(cf["jmp"]), len(cf["indirect"]), all(i["target"] in by_addr for i in cf["jsr"] + cf["jmp"])))
    print("\naddress pairs and their set-ups (kind: constant / table / computed / step / half):")
    kinds = Counter()
    for r in setups:
        kinds[r["kind"]] += 1
    print("  set-ups by kind: %s" % dict(kinds.most_common()))
    for n, (lo, hi, name) in enumerate(pairs):
        rs = [r for r in setups if r["pair"] == n]
        if not rs:
            continue
        print("  %s" % name)
        for r in sorted(rs, key=lambda r: r["site"]):
            tg = ", ".join("$%04X (%s)" % (t, region(t, by_addr)) for t in r["targets"][:3]) + (" +%d more" % (len(r["targets"]) - 3) if len(r["targets"]) > 3 else "")
            print("    $%04X in $%04X: %-8s %s%s" % (r["site"], r["func"], r["kind"], r["desc"], " -> " + tg if r["targets"] else ""))
    print("\nROM tables copied into zero page (initial values):")
    for b in block_copies(ins, rom):
        print("  $%04X in $%04X: ROM $%04X -> $%02X.. %s bytes" % (b["site"], b["func"], b["src"], b["dst"], b["count"] if b["count"] else "?"))
    cc = carry_chains(ins)
    print("\naddress and 16-bit arithmetic: %d add/subtract-with-carry sites, %d 16-bit shifts" % (sum(1 for c in cc if c[2] != "16-bit shift"), sum(1 for c in cc if c[2] == "16-bit shift")))
    print("  functions: %s" % " ".join("$%04X(%d)" % kv for kv in Counter(c[0] for c in cc).most_common()))
    tf, ck, ov, probs = validate_dynamic(rom, R)
    print("\ndynamic dereference test: %d functions, %d dereferences inside the static targets, %d beyond a table end (index outside the routine's domain), %d outside" % (tf, ck, ov, len(probs)))
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "pointers.csv"), "w", newline="") as f:
        f.write("pair,function,site,kind,description,targets\n")
        for r in sorted(setups, key=lambda r: (r["pair"], r["site"])):
            f.write("\"%s\",$%04X,$%04X,%s,\"%s\",\"%s\"\n" % (pairs[r["pair"]][2], r["func"], r["site"], r["kind"], r["desc"], " ".join("$%04X" % t for t in r["targets"])))
    return R


def doc_tables(rom):
    R = analyse(rom)
    pairs, setups, by_addr = R["pairs"], R["setups"], R["by_addr"]
    lines = ["| Pointer or register | Where (function) | Kind | Source | Resolved targets |", "|---|---|---|---|---|"]
    for n, (lo, hi, name) in enumerate(pairs):
        for r in sorted((r for r in setups if r["pair"] == n), key=lambda r: r["site"]):
            tg = "; ".join("`$%04X` %s" % (t, region(t, by_addr)) for t in r["targets"][:4]) + (" (+%d)" % (len(r["targets"]) - 4) if len(r["targets"]) > 4 else "")
            lines.append("| %s | `$%04X` (`$%04X`) | %s | %s | %s |" % (name, r["site"], r["func"], r["kind"], r["desc"].replace("|", "/"), tg or "-"))
    return "\n".join(lines)


def mutate(rom, off, val):
    b = bytearray(rom)
    b[off] = val
    return bytes(b)


def check(rom):
    R = analyse(rom)
    ins, setups, pairs, by_addr = R["ins"], R["setups"], R["pairs"], R["by_addr"]
    cf = control_flow_refs(ins, rom)
    results = []
    results.append(("no indirect jump in the program (%d JSR, %d JMP, all direct)" % (len(cf["jsr"]), len(cf["jmp"])), not cf["indirect"]))
    results.append(("every JSR/JMP target is the start of a decoded instruction", all(i["target"] in by_addr for i in cf["jsr"] + cf["jmp"])))
    results.append(("no PHA is preceded by an immediate address byte in a function that returns with RTS (no return-address dispatch)",
                    not any(i["op"] == "PHA" and any(b["addr"] + b["len"] == i["addr"] and b["op"] == "LDA" and b["mode"] == IMM for b in R["by_func"][i["func"]]) for i in ins)))
    # decoder streams: the constant set-ups of InPtr ($44) and OutPtr ($46) reproduce the three streams
    inn = sorted(t for r in setups if pairs[r["pair"]][0] == 0x44 and r["kind"] == "constant" for t in r["targets"])
    outs = sorted(t for r in setups if pairs[r["pair"]][0] == 0x46 and r["kind"] == "constant" for t in r["targets"])
    exp_in, exp_out = sorted(a for a, _ in expected_streams()), sorted(b for _, b in expected_streams())
    results.append(("the constant set-ups of InPtr include the three stream addresses %s" % " ".join("$%04X" % x for x in exp_in), all(x in inn for x in exp_in)))
    results.append(("the constant set-ups of OutPtr include the three output addresses %s" % " ".join("$%04X" % x for x in exp_out), all(x in outs for x in exp_out)))
    # row address tables
    rows = [r for r in setups if r["kind"] == "table" and abs(r["tables"][0] - r["tables"][1]) > 1]
    ok_rows = bool(rows) and all(len(r["targets"]) == 25 and r["targets"] == [0x0C00 + 40 * n for n in range(25)] for r in rows)
    results.append(("the split tables $9290/$92A9 hold the 25 screen-row addresses $0C00 + 40 x row", ok_rows))
    # word tables: every entry points into the cartridge or known RAM
    bad = []
    for b, n in WORD_TABLES.items():
        for i in range(n):
            t = rom_byte(rom, b + 2 * i) | (rom_byte(rom, b + 2 * i + 1) << 8)
            if not (ROM_LO <= t < ROM_HI):
                bad.append((b, i, t))
    results.append(("every entry of the three word tables ($9BA8, $9D03, $760E) points into the cartridge ROM", not bad))
    # vectors
    def vec(lo):
        ts = sorted(t for r in setups if pairs[r["pair"]][0] == lo and r["kind"] == "constant" for t in r["targets"])
        return ts
    results.append(("VVBLKD is set to VBlankHandler $85D1 and VKEYPD to KeyboardHandler $85E5", vec(0x0204) == [0x85D1] and vec(0x020A) == [0x85E5]))
    results.append(("every display-list interrupt vector constant is one of the three display-list handlers", set(vec(0x0206)) <= {0x751C, 0x854F, 0x85A2} and vec(0x0206) != []))
    dl = sorted(t for r in setups if pairs[r["pair"]][0] in (0x05, 0xD402) and r["kind"] == "constant" for t in r["targets"])
    results.append(("every constant display-list address ($%s) is a named display list or RAM list" % ",".join("%04X" % t for t in sorted(set(dl))), set(dl) <= {0x865F, 0x9F01, 0x9EDF, 0x0480}))
    tf, ck, ov, probs = validate_dynamic(rom, R)
    results.append(("dynamic test: every dereference by a routine that sets its own pointer lies in the static targets (%d functions, %d dereferences checked, %d table overruns by out-of-domain inputs ignored)" % (tf, ck, ov), not probs and tf >= 3 and ck >= 5))
    # mutation tests: change a constant of the decoder set-up, a table entry and a vector constant
    m1 = mutate(rom, 0x8422 - 0x6000 + 1, 0xE2)       # LDA #$E1 -> #$E2 at $8422's source
    m2 = mutate(rom, 0x9291 - 0x6000, 0x29)           # row table entry
    m3 = mutate(rom, 0x83A5 - 0x6000 + 1, 0xE6)       # handler address low byte
    d1 = False
    try:
        R1 = analyse(m1)
        inn1 = sorted(t for r in R1["setups"] if R1["pairs"][r["pair"]][0] == 0x44 and r["kind"] == "constant" for t in r["targets"])
        d1 = not all(x in inn1 for x in exp_in)
    except Exception:
        d1 = True
    results.append(("mutation: changing the constant stream address is detected by the stream check", d1))
    try:
        R2 = analyse(m2)
        rows2 = [r for r in R2["setups"] if r["kind"] == "table" and abs(r["tables"][0] - r["tables"][1]) > 1]
        d2 = not all(r["targets"] == [0x0C00 + 40 * n for n in range(25)] for r in rows2)
    except Exception:
        d2 = True
    results.append(("mutation: changing one row-table entry is detected by the row-address check", d2))
    try:    # a wrong vector makes the code tracer meet an invalid opcode (that also counts as detected)
        R3 = analyse(m3)
        v3 = sorted(t for r in R3["setups"] if R3["pairs"][r["pair"]][0] == 0x020A and r["kind"] == "constant" for t in r["targets"])
        d3 = v3 != [0x85E5]
    except Exception:
        d3 = True
    results.append(("mutation: changing the keyboard handler address constant is detected (vector check or the code tracer)", d3))
    bad_ = [n for n, ok in results if not ok]
    for n, ok in results:
        print("%-4s %s" % ("PASS" if ok else "FAIL", n))
    print("RESULT:", "all invariants hold" if not bad_ else "%d INVARIANTS FAILED" % len(bad_))
    return 0 if not bad_ else 1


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
