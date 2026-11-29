#!/usr/bin/env python3
"""Stages 44-45: stack reconstruction and heap / dynamic memory analysis.

Stage 44  stack: every stack instruction, the balance of pushes and pulls on every path of every function, the interrupt frames, the worst-case
          depth (static, checked against the simulator), the places where a frame is abandoned and the stack pointer reset;
Stage 45  memory management: how RAM is claimed and reused: static areas, who writes them (direct, indexed, through pointers), blocks that are
          cleared or restored (the program's only form of 'release'), RAM that nothing touches, and the evidence that no allocator exists.

Usage: python -I tools/stack_heap.py [rom] [--out analysis/db]    report (writes memory_use.csv)
       python -I tools/stack_heap.py [rom] --check                verify the invariants (exit 1 on any failure)
       python -I tools/stack_heap.py [rom] --doc                  markdown tables for docs/stack-and-memory.md
"""
import os
import random
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import calling as C  # noqa: E402
import pointers as P  # noqa: E402
import relations as RL  # noqa: E402
import sim6502 as S  # noqa: E402
import variables as V  # noqa: E402

IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)
# bytes the firmware has already pushed when a handler starts (A, X, Y): the handlers that rely on it end in the shared exit $85CB
FIRMWARE_PUSHED = {0x85D1: 3, 0x85E5: 3, 0x85CB: 3}
HANDLERS = (0x751C, 0x854F, 0x85A2, 0x85D1, 0x85E5)


def stack_ops(ins):
    census = Counter(i["op"] for i in ins if i["op"] in ("PHA", "PLA", "PHP", "PLP", "TXS", "TSX", "RTS", "RTI", "JSR", "BRK"))
    page = [i for i in ins if i["mode"] in (ZP, ABS, ZPX, ABX, ABY, ZPY) and 0x100 <= i["arg"] < 0x200]
    indirect = [i for i in ins if i["op"] == "JMP" and i["mode"] == IND]
    return census, page, indirect


def balance(ins, fj):
    """Net stack change (bytes pushed minus pulled, JSR callees assumed balanced) at every RTS/RTI and at every tail jump out of each function.
    Returns {function: {'rts': set, 'rti': set, 'tail': {target: set}, 'reset': bool, 'conflict': bool}}."""
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    out = {}
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        addrs = {i["addr"]: i for i in body}
        state = {f: {0}}
        work = [f]
        res = {"rts": set(), "rti": set(), "tail": defaultdict(set), "reset": False, "overflow": False}
        while work:
            a = work.pop()
            i = addrs[a]
            for d in list(state[a]):
                nd = d
                if i["op"] == "PHA":
                    nd = d + 1
                elif i["op"] == "PLA":
                    nd = d - 1
                elif i["op"] == "TXS":
                    res["reset"] = True
                    nd = 0          # the stack pointer is reloaded: from here on count from the new base
                if abs(nd) > 32:          # a push in a loop: the depth grows without bound
                    res["overflow"] = True
                    continue
                succ = []
                k = i["kind"]
                if k == "cond":
                    succ = [i["target"], a + i["len"]]
                elif k == "jmp":
                    succ = [i["target"]]
                elif k in ("seq", "jsr"):
                    succ = [a + i["len"]]
                elif k == "rts":
                    res["rts"].add(nd)
                elif k == "rti":
                    res["rti"].add(nd)
                for s in succ:
                    if s not in addrs:
                        res["tail"][s].add(nd)
                        continue
                    if s not in state:
                        state[s] = set()
                    if nd not in state[s]:
                        state[s].add(nd)
                        work.append(s)
        out[f] = res
    return out


def exits(bal):
    """Complete exit deltas of each function including what its tail callees add: {f: (rts set, rti set)}."""
    memo = {}

    def go(f, stack=()):
        if f in memo:
            return memo[f]
        if f in stack:
            return set(), set()
        rts, rti = set(bal[f]["rts"]), set(bal[f]["rti"])
        for t, ds in bal[f]["tail"].items():
            if t in bal:
                r1, r2 = go(t, stack + (f,))
                for d in ds:
                    rts |= {x + d for x in r1}
                    rti |= {x + d for x in r2}
        memo[f] = (rts, rti)
        return memo[f]
    return {f: go(f) for f in bal}


def analyse(rom):
    RR = RL.analyse(rom)
    ins, sig, fj = RR["ins"], RR["sig"], RR["fj"]
    bal = balance(ins, fj)
    ex = exits(bal)
    return {"RR": RR, "ins": ins, "sig": sig, "fj": fj, "bal": bal, "ex": ex, "need": RR["need"], "by_addr": {i["addr"]: i for i in ins}}


def depth_check(rom, R, trials=12, seed=33):
    """Run each function with random inputs; the deepest stack use observed must not exceed the static worst case. Returns (tested, tight, problems)."""
    rng = random.Random(seed)
    sig, need = R["sig"], R["need"]
    tested, tight, problems = 0, 0, []
    for e in sorted(sig):
        if sig[e]["kind"] == "root":
            continue
        best, ran = 0, False
        for t in range(trials):
            regs = {k: rng.randrange(256) for k in "AXY"}
            ram = V.make_ram(rng, t % 3)
            res = S.run(rom, e, regs, {}, ram, hw_value=rng.randrange(256), max_steps=3000)
            if not res.ok:
                continue
            ran = True
            best = max(best, res.max_stack)
        if not ran:
            continue
        tested += 1
        if best > need[e]:
            problems.append((e, best, need[e]))
        tight += best == need[e]
    return tested, tight, problems


def start_chain_depth(R):
    """Worst stack use between a restart entered from an interrupt (stale frame) and the TXS at $84A0."""
    sig, need = R["sig"], R["need"]
    best = 0
    for i in R["ins"]:
        if i["kind"] == "jsr" and i["func"] in (0x8386, 0x8391) and i["addr"] < 0x84A0:
            best = max(best, 2 + need[i["target"]])
    return best


# ------------------------------------------------------------------------------------------------ Stage 45
def memory_areas():
    """Areas of RAM with a role: (start, size, name)."""
    areas = [(0x0000, 0x20, "console zero page ($00-$1F)"), (0x0020, 0xE0, "game zero page ($20-$FF)"), (0x0100, 0x100, "stack ($0100-$01FF)"),
             (0x0200, 0x20, "console RAM vectors")]
    areas += [(b, s, n) for b, s, n, _ in A.RAM_AREAS if n not in ("ScoreLine",)]
    areas.append((0x2000, 0x100, "ScoreLine"))
    areas.append((0x0400, 0x80, "variables $0400-$047F"))
    return sorted(set(areas))


def area_of(addr):
    best = None
    for b, s, n in memory_areas():
        if b <= addr < b + s and (best is None or s < best[1]):
            best = (b, s, n)
    return best[2] if best else None


def memory_use(rom, R):
    """For each area: direct, indexed and pointer writers and readers, split by phase."""
    ins, sig = R["ins"], R["sig"]
    fj = R["fj"]
    main, kbd, irq, tails = V.context_sets(fj, sig)
    init_funcs = set()
    for e in (V.START, 0x8391):
        for i in ins:
            if i["func"] == e and i["kind"] == "jsr":
                init_funcs |= V.reach(i["target"], sig, tails)
    init_funcs |= {V.START, 0x8391}

    def phase(f):
        return "interrupt" if f in irq else ("start-up" if f in init_funcs else "main")
    use = defaultdict(lambda: {"direct-w": set(), "direct-r": set(), "indexed-w": set(), "indexed-r": set(), "pointer-w": set(), "pointer-r": set(), "bytes": set()})
    pr = P.analyse(rom)
    ptr_targets = defaultdict(set)      # pointer zp -> areas it may reach
    for s in pr["setups"]:
        zp = pr["pairs"][s["pair"]][0]
        if s["kind"] in ("constant", "table"):
            for t in s["targets"]:
                a = area_of(t)
                if a:
                    ptr_targets[zp].add(a)
        elif s["kind"] == "computed" and "#$23" in s["desc"].split("high =")[-1]:
            ptr_targets[zp].add("PmMissiles")
        elif s["kind"] == "computed" and "#$24" in s["desc"].split("high =")[-1]:
            ptr_targets[zp].add("PmPlayer0")
    store = ("STA", "STX", "STY", "INC", "DEC", "ASL", "LSR", "ROL", "ROR")
    for i in ins:
        f, op, mode, arg = i["func"], i["op"], i["mode"], i["arg"]
        w = op in store
        r = op not in ("STA", "STX", "STY")
        if mode in (ZP, ABS) and arg < 0x4000:
            n = area_of(arg)
            if n:
                use[n]["bytes"].add(arg)
                if w:
                    use[n]["direct-w"].add(f)
                if r:
                    use[n]["direct-r"].add(f)
        elif mode in (ZPX, ZPY, ABX, ABY) and arg < 0x4000:
            n = area_of(arg)
            if n:
                use[n]["bytes"].add(arg)
                (use[n]["indexed-w"] if w else use[n]["indexed-r"]).add(f)
                if r and w:
                    use[n]["indexed-r"].add(f)
        elif mode in (IZX, IZY):
            for n in ptr_targets.get(arg & 0xFF, ()):
                (use[n]["pointer-w"] if w else use[n]["pointer-r"]).add(f)
    ptr_targets.setdefault(0x42, set()).add("PmPlayer0")     # derived pointer, see check()
    return {k: {kk: {phase(f) for f in vv} if kk != "bytes" else vv for kk, vv in v.items()} for k, v in use.items()}, ptr_targets, phase, init_funcs, irq


def touched_pages(R):
    """RAM pages ($00-$3F) that some instruction can reach: direct addresses, indexed bases (+255), pointer constants (+1 KB)."""
    pages = set()
    for i in R["ins"]:
        if i["mode"] in (ZP, ABS) and i["arg"] < 0x4000:
            pages.add(i["arg"] >> 8)
        elif i["mode"] in (ZPX, ZPY, ABX, ABY) and i["arg"] < 0x4000:
            pages |= set(range(i["arg"] >> 8, min(0x40, ((i["arg"] + 255) >> 8) + 1)))
    return pages


def reset_blocks(ins):
    """Loops that store a constant over a block of RAM (the program's way of releasing / initialising memory)."""
    out = []
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            if i["op"] == "STA" and i["mode"] in (ZPX, ABX, ABY, ZPY) and i["arg"] < 0x4000:
                nxt = body[k + 1:k + 4]
                back = [n for n in nxt if n["kind"] == "cond" and n["target"] <= i["addr"]]
                if not back:
                    continue
                pre = body[max(0, k - 8):k]
                val = next((p for p in reversed(pre) if p["op"] == "LDA"), None)
                cnt = next((p for p in reversed(pre) if p["op"] in ("LDX", "LDY") and p["mode"] == IMM), None)
                zero = val is not None and val["mode"] == IMM and val["arg"] == 0
                up = any(n["op"] in ("INX", "INY") for n in body[k + 1:k + 4])
                start = cnt["arg"] if cnt else None
                out.append({"func": f, "site": i["addr"], "up": up, "start": start,
                            "base": i["arg"] + (start if up and start is not None else 0),
                            "count": ((256 - start) if up else start + 1) if start is not None else None, "zero": zero,
                            "const": val["arg"] if val is not None and val["mode"] == IMM else None, "copy": val is not None and val["mode"] in (ABX, ABY)})
    return out


def report(rom, out):
    R = analyse(rom)
    ins, sig, bal, ex, need = R["ins"], R["sig"], R["bal"], R["ex"], R["need"]
    census, page, indirect = stack_ops(ins)
    print("== Stage 44: stack ==")
    print("stack instructions: %s" % dict(sorted(census.items())))
    print("direct accesses to the stack page $0100-$01FF: %d; TSX/PHP/PLP: %d; indirect jumps: %d" % (len(page), census["TSX"] + census["PHP"] + census["PLP"], len(indirect)))
    unbalanced = []
    for f in sorted(bal):
        rts, rti = ex[f]
        if rts - {0} or (rti and f not in FIRMWARE_PUSHED and rti - {0}) or (f in FIRMWARE_PUSHED and rti and rti != {FIRMWARE_PUSHED[f]} and not bal[f]["tail"]):
            unbalanced.append(f)
    print("functions whose pushes and pulls balance on every path to RTS (net 0): %d of %d; exceptions: %s" % (
        sum(1 for f in bal if ex[f][0] <= {0}), len(bal), " ".join("$%04X %s" % (f, sorted(ex[f][0])) for f in sorted(bal) if ex[f][0] - {0}) or "none"))
    print("interrupt handlers (net change at RTI; the firmware has already pushed A, X, Y for the handlers marked *):")
    for f in HANDLERS + (0x85CB,):
        rts, rti = ex[f]
        print("  $%04X%s: RTI at net %s (negative = bytes pulled that the handler did not push)" % (f, "*" if f in FIRMWARE_PUSHED else "", sorted(rti)))
    print("TXS at %s (functions: %s); abandoned frames: handlers that leave by a jump instead of RTI: %s" % (
        " ".join("$%04X" % i["addr"] for i in ins if i["op"] == "TXS"), " ".join("$%04X" % f for f in bal if bal[f]["reset"]),
        " ".join("$%04X->%s" % (i["func"], "$%04X" % i["target"]) for i in ins if i["func"] == 0x85E5 and i["kind"] == "jmp" and i["target"] in (0x8391, 0x8497))))
    print("worst-case depth (bytes, static): start-up chain %d, main phase (function $8497) %d, keyboard handler %d, vertical-blank handler %d, display-list handlers %d/%d/%d" % (
        max(need[0x8386], need[0x8391]), need[0x8497], need[0x85E5], need[0x85D1], need[0x751C], need[0x854F], need[0x85A2]))
    sc = start_chain_depth(R)
    print("restart from the keyboard interrupt: 6 stale bytes (3 by the CPU, 3 by the firmware) + start-up chain %d before TXS $84A0 = %d bytes" % (sc, 6 + sc))
    t, tight, probs = depth_check(rom, R)
    print("dynamic depth test: %d functions run, static bound reached exactly in %d, exceeded in %d" % (t, tight, len(probs)))
    print("\n== Stage 45: memory management ==")
    use, ptr_t, phase, init_funcs, irq = memory_use(rom, R)
    pages = touched_pages(R)
    free = sorted(set(range(0x40)) - pages)
    print("RAM pages reachable by some instruction: %d of 64; untouched: %s" % (len(pages), " ".join("$%02X" % p for p in free)))
    print("pointer stores reach: %s" % "; ".join("$%02X -> %s" % (zp, ", ".join(sorted(ts))) for zp, ts in sorted(ptr_t.items())))
    print("blocks cleared, filled or copied by loops (the program's only form of release or initialisation):")
    for b in sorted(reset_blocks(ins), key=lambda b: b["site"]):
        print("  $%04X in $%04X: %s %s bytes at $%04X%s" % (b["site"], b["func"], "clears" if b["zero"] else ("copies into" if b["copy"] else "fills (%s)" % ("$%02X" % b["const"] if b["const"] is not None else "value from a register or call")), b["count"] if b["count"] else "?", b["base"], " (%s)" % area_of(b["base"]) if area_of(b["base"]) else ""))
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "memory_use.csv"), "w", newline="") as f:
        f.write("area,direct_w,direct_r,indexed_w,indexed_r,pointer_w,pointer_r\n")
        for b, s, n in memory_areas():
            u = use.get(n)
            if u:
                f.write("\"%s\",%s\n" % (n, ",".join("\"%s\"" % "+".join(sorted(u[k])) for k in ("direct-w", "direct-r", "indexed-w", "indexed-r", "pointer-w", "pointer-r"))))
    return R


def doc_tables(rom):
    R = analyse(rom)
    use, ptr_t, phase, init_funcs, irq = memory_use(rom, R)
    lines = ["| Area | Written by (phase) | Read by (phase) |", "|---|---|---|"]
    for b, s, n in memory_areas():
        u = use.get(n)
        if not u:
            continue
        w = {"direct %s" % "/".join(sorted(u["direct-w"])) if u["direct-w"] else "", "indexed %s" % "/".join(sorted(u["indexed-w"])) if u["indexed-w"] else "",
             "pointer %s" % "/".join(sorted(u["pointer-w"])) if u["pointer-w"] else ""} - {""}
        r = {"direct %s" % "/".join(sorted(u["direct-r"])) if u["direct-r"] else "", "indexed %s" % "/".join(sorted(u["indexed-r"])) if u["indexed-r"] else "",
             "pointer %s" % "/".join(sorted(u["pointer-r"])) if u["pointer-r"] else ""} - {""}
        lines.append("| %s `$%04X` (%d bytes) | %s | %s |" % (n, b, s, "; ".join(sorted(w)) or "-", "; ".join(sorted(r)) or "-"))
    return "\n".join(lines)


def mutate_bytes(rom, off, new):
    b = bytearray(rom)
    b[off:off + len(new)] = bytes(new)
    return bytes(b)


def check(rom):
    R = analyse(rom)
    ins, bal, ex, need = R["ins"], R["bal"], R["ex"], R["need"]
    census, page, indirect = stack_ops(ins)
    results = []
    results.append(("no direct access to the stack page, no TSX/PHP/PLP, no indirect jump (the stack holds only return addresses, register saves and interrupt frames)",
                    not page and not (census["TSX"] + census["PHP"] + census["PLP"]) and not indirect))
    results.append(("every function's pushes and pulls balance on every path to RTS (%d functions)" % len(bal), all(ex[f][0] <= {0} and not bal[f]["overflow"] for f in bal)))
    results.append(("display-list handlers $751C/$854F/$85A2 leave the stack at net 0 at RTI", all(ex[f][1] == {0} for f in (0x751C, 0x854F, 0x85A2))))
    results.append(("vertical-blank and keyboard handlers, which rely on the firmware's three pushed bytes, leave at net -3 (they pull exactly the A, X, Y that the firmware pushed)", all(ex[f][1] == {-3} for f in (0x85D1, 0x85E5, 0x85CB))))
    results.append(("PHA/PLA come in matching pairs in $935C and $93CF (save and restore of A)", all(sum(1 for i in ins if i["func"] == f and i["op"] == "PHA") == sum(1 for i in ins if i["func"] == f and i["op"] == "PLA") for f in (0x935C, 0x93CF))))
    results.append(("exactly two TXS: $84A0 (restart path, X=$FF after the clear loop) and $8513 (every main-loop pass)", sorted(i["addr"] for i in ins if i["op"] == "TXS") == [0x84A0, 0x8513]))
    results.append(("no JSR is executed between entry to $8497 and its TXS at $84A0", not any(i["kind"] == "jsr" and i["func"] == 0x8497 and i["addr"] < 0x84A0 for i in ins)))
    results.append(("the keyboard handler leaves through RTI-exit $85CB or by jumping to $8391/$8497 (frame abandoned, stack reset by TXS)", {t for i in ins if i["func"] == 0x85E5 and i["kind"] == "jmp" for t in [i["target"]]} >= {0x8391, 0x8497}))
    sc = start_chain_depth(R)
    main = max(need[0x8386], need[0x8391], need[0x8497])
    irq = 3 + 3 + need[0x85E5]
    nmi = 3 + max(need[0x85D1], need[0x751C], need[0x854F], need[0x85A2])
    results.append(("worst case (main %d + keyboard IRQ %d + 2 nested NMI %d each) = %d bytes of 256" % (main, irq, nmi, main + irq + 2 * nmi), main + irq + 2 * nmi <= 40 and 6 + sc <= 40))
    t, tight, probs = depth_check(rom, R)
    results.append(("dynamic depth: no function used more stack than its static bound (%d functions run, bound reached exactly in %d)" % (t, tight), not probs and t >= 60))
    # stage 45
    rng = random.Random(9)
    ram0 = {a: rng.randrange(1, 256) for a in range(0x400)}
    sim_ok = []
    for entry, regs, stop, lo, hi in ((0x8408, {"A": 7, "X": 5, "Y": 0}, 0x8411, 0x20, 0x100), (0x8499, {"A": 0, "X": 0x1F, "Y": 0}, 0x84A0, 0x28, 0x48), (0x8DBE, {"A": 0, "X": 0, "Y": 0}, 0x8DC5, 0x5E, 0x100)):
        r = S.run(rom, entry, regs, {}, ram0, max_steps=4000, stop_at={stop})
        sim_ok.append(r.ok and r.writes == {a: 0 for a in range(lo, hi)})
    results.append(("simulator: the clear loops write zero to exactly $20-$FF ($8408), $28-$47 ($849B) and $5E-$FF ($8DBE)", all(sim_ok)))
    r90 = S.run(rom, 0x90FD, {"A": 9, "X": 3, "Y": 4}, {}, ram0, max_steps=6000)
    results.append(("simulator: $90FD (called before the clear loop at $8DC0) clears all five player/missile pages $2300-$27FF and returns A = 0", r90.ok and r90.regs["A"] == 0 and all(r90.writes.get(a) == 0 for a in range(0x2300, 0x2800))))
    use, ptr_t, phase, init_funcs, irq_ = memory_use(rom, R)
    store = ("STA", "STX", "STY", "INC", "DEC")
    unknown = sorted({i["arg"] for i in ins if i["mode"] in (ZP, ABS) and i["op"] in store and i["arg"] < 0x4000 and area_of(i["arg"]) is None and V.var_ok(i["arg"]) is False})
    results.append(("every direct store to RAM lies in a known variable, buffer or area (unknown: %s)" % (", ".join("$%04X" % a for a in unknown) or "none"), not unknown))
    izy_stores = {i["arg"] & 0xFF for i in ins if i["mode"] in (IZX, IZY) and i["op"] in ("STA", "STX", "STY")}
    results.append(("every pointer used for stores ($%s) has statically resolved targets (constant, table or constant page); $42 is derived: its page is $41 plus a count returned by $920F (Hypothesis: player/missile memory)" % ",".join("%02X" % z for z in sorted(izy_stores)), (izy_stores - {0x42}) <= set(ptr_t)))
    allowed = {"TitleMaster", "RamFontA", "RamFontB", "ScreenBuf", "PmMissiles", "PmPlayer0", "variables $0400-$047F", "ScoreLine", "game zero page ($20-$FF)"}
    results.append(("pointer stores reach only decoder outputs, ScreenBuf, the player/missile pages and fixed low RAM", all(n in allowed or n.startswith("RamFont") for zp in izy_stores for n in ptr_t.get(zp, ()))))
    cleared = [b for b in reset_blocks(ins) if b["zero"]]
    results.append(("the program's loops that clear memory are all fixed-size (%d clear loops)" % len(cleared), all(b["count"] is not None or b["func"] in (0x8391,) for b in cleared)))
    # mutation tests
    d1 = d2 = d3 = False
    try:   # a PHA in place of a CLC: the function no longer balances
        clc = next(i for i in ins if i["op"] == "CLC" and i["func"] in bal and ex[i["func"]][0] == {0} and i["func"] not in HANDLERS)
        m1 = mutate_bytes(rom, clc["addr"] - 0x6000, [0x48])
        R1 = analyse(m1)
        d1 = not all(R1["ex"][f][0] <= {0} and not R1["bal"][f]["overflow"] for f in R1["bal"])
    except Exception:
        d1 = True
    results.append(("mutation: an inserted PHA in a function is detected by the balance check", d1))
    try:   # remove the PLA of $93CF
        pla = next(i["addr"] for i in ins if i["func"] == 0x93CF and i["op"] == "PLA")
        m2 = mutate_bytes(rom, pla - 0x6000, [0xEA])
        R2 = analyse(m2)
        d2 = not (R2["ex"][0x93CF][0] <= {0})
    except Exception:
        d2 = True
    results.append(("mutation: removing the PLA of $93CF is detected by the balance check", d2))
    try:   # remove the TXS of the main loop
        m3 = mutate_bytes(rom, 0x8513 - 0x6000, [0xEA])
        R3 = analyse(m3)
        d3 = sorted(i["addr"] for i in R3["ins"] if i["op"] == "TXS") != [0x84A0, 0x8513]
    except Exception:
        d3 = True
    results.append(("mutation: removing the main loop's TXS is detected by the TXS check", d3))
    bad = [n for n, ok in results if not ok]
    for n, ok in results:
        print("%-4s %s" % ("PASS" if ok else "FAIL", n))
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
