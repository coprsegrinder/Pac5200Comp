#!/usr/bin/env python3
"""Stages 41-43: global variables, local (scratch) variables and register usage.

Stage 41  every RAM/zero-page variable that is accessed by direct address gets a lifetime class and a role with evidence:
          persistent state (live at the top of the main loop, or shared with an interrupt handler), inter-function communication
          variables, and variables that are only ever scratch;
Stage 42  scratch variables: variables whose value never flows across a function entry (each function defines them before use),
          confirmed dynamically by running every function in the 6502 simulator with the variable flipped;
Stage 43  register usage: how A, X and Y are used (index, counter, pointer offset, accumulator, transfer), per function and overall.

Method: instruction patterns of the reached code (tools/trace_opcodes.py through tools/calling.py) plus the whole-program liveness
of tools/calling.py. Roles are classified from observable behaviour only (stored constants, comparisons, increments, indexing,
hardware stores); the classifier is validated on the variables whose roles were already established in earlier steps.

Usage: python -I tools/variables.py [rom] [--out analysis/db]   report (writes variables.csv, registers.csv)
       python -I tools/variables.py [rom] --check               verify the invariants (exit 1 on any failure)
       python -I tools/variables.py [rom] --show 21             print everything known about one variable
"""
import os
import random
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import calling as C  # noqa: E402
import effects as E  # noqa: E402
import sim6502 as S  # noqa: E402

IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)
READ_OPS = {"LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "ADC", "SBC", "AND", "ORA", "EOR", "BIT"}
STORE_OPS = {"STA", "STX", "STY"}
RMW_OPS = {"INC", "DEC", "ASL", "LSR", "ROL", "ROR"}
BRANCHES = {"BEQ", "BNE", "BMI", "BPL", "BCC", "BCS", "BVC", "BVS"}
HANDLERS = {0x751C, 0x854F, 0x85D1, 0x85A2, 0x85E5, 0x85CB}
NMI_HANDLERS = (0x85D1, 0x751C, 0x854F, 0x85A2)
MAIN_LOOP = 0x850B
START = 0x8386
CLEAR_LOOP_STORE = 0x840C   # STA $00,X inside the start-up loop that clears zero page $20-$FF
# program-wide RAM areas that are buffers (indexed or block accessed); a fixed offset inside them is an element, not a variable
BUFFER_AREAS = [(b, s, n) for b, s, n, _ in A.RAM_AREAS if s >= 0x100 and n != "ScoreLine"] + [(0x2000, 0x28, "ScoreLine")]


def var_ok(addr):
    """Is this direct RAM address treated as a scalar variable (zero page, console vectors, low RAM, spare bytes)?"""
    if addr >= 0x4000:
        return False
    for b, s, _ in BUFFER_AREAS:
        if b <= addr < b + s:
            return False
    return True


def name_of(addr):
    return A.ram_name(addr) or "$%04X" % addr


def hex4(a):
    return "$%04X" % a if a >= 0x100 else "$%02X" % a


def reach(root, sig, tails, skip=()):
    seen, work = set(), [root]
    while work:
        x = work.pop()
        if x in seen or x in skip:
            continue
        seen.add(x)
        work += list(sig[x]["callees"]) + list(tails[x])
    return seen


class V:
    """Everything observed about one variable."""

    def __init__(self, addr):
        self.addr = addr
        self.readers, self.writers = set(), set()
        self.ops = Counter()
        self.imm_stores = Counter()
        self.copy_from, self.copy_to = set(), set()
        self.cmp_imm = Counter()
        self.masks = Counter()
        self.branches = Counter()
        self.index_use = 0       # LDX/LDY v
        self.arith = 0           # ADC/SBC v or add/sub of v
        self.hw_out, self.hw_in = set(), set()
        self.ptr = 0             # used as (v),Y / (v,X)
        self.modify = Counter()  # LDA v / ALU immediate / STA v read-modify-write patterns
        self.indexed = 0         # used as the base of an indexed access
        self.abs_access = 0
        self.sites = []

    def funcs(self):
        return self.readers | self.writers


def scan(ins):
    """Collect the access patterns of every directly addressed variable."""
    vs = {}

    def get(a):
        if a not in vs:
            vs[a] = V(a)
        return vs[a]
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            op, mode, arg = i["op"], i["mode"], i["arg"]
            prev = body[k - 1] if k and body[k - 1]["addr"] + body[k - 1]["len"] == i["addr"] and body[k - 1]["kind"] == "seq" else None
            nxt = [body[k + j] for j in range(1, 4) if k + j < len(body) and body[k + j]["addr"] == body[k + j - 1]["addr"] + body[k + j - 1]["len"]]
            if mode in (IZX, IZY):
                for a in (arg & 0xFF, (arg + 1) & 0xFF):
                    v = get(a)
                    v.readers.add(f)
                    v.ptr += 1 if a == (arg & 0xFF) else 0
                    v.ops["ptr"] += 1
                continue
            if mode in (ZPX, ZPY, ABX, ABY) and arg < 0x4000:
                v = get(arg)
                v.indexed += 1
                (v.writers if op in STORE_OPS | RMW_OPS else v.readers).add(f)
                continue
            if mode not in (ZP, ABS) or arg >= 0x4000:
                continue
            v = get(arg)
            if mode == ABS:
                v.abs_access += 1
            v.sites.append(i["addr"])
            v.ops[op] += 1
            if op in READ_OPS:
                v.readers.add(f)
            if op in STORE_OPS | RMW_OPS:
                v.writers.add(f)
            if op in RMW_OPS:
                v.readers.add(f)
            if op in STORE_OPS:
                reg = op[2]
                if prev is not None and prev["op"] == "LD" + reg and prev["mode"] == IMM:
                    v.imm_stores[prev["arg"]] += 1
                if prev is not None and prev["op"] == "LDA" and prev["mode"] in (ZP, ABS) and prev["arg"] < 0x4000 and op == "STA":
                    v.copy_from.add(prev["arg"])
                    get(prev["arg"]).copy_to.add(arg)
                if prev is not None and prev["op"] in ("TXA", "TYA", "TAX", "TAY"):
                    v.ops["from_reg"] += 1
                if op == "STA":
                    window = body[max(0, k - 3):k]
                    for j, p in enumerate(window):
                        if p["op"] == "LDA" and p["mode"] in (ZP, ABS) and p["arg"] == arg:
                            for q in window[j + 1:]:
                                if q["op"] in ("EOR", "AND", "ORA", "ADC", "SBC") and q["mode"] == IMM:
                                    v.modify[(q["op"], q["arg"])] += 1
                                elif q["op"] in ("ASL", "LSR", "ROL", "ROR") and q["mode"] == ACC:
                                    v.modify[(q["op"], None)] += 1
            if op in READ_OPS - {"BIT"}:
                if nxt:
                    n0 = nxt[0]
                    if op in ("LDA", "LDX", "LDY") and n0["op"] in BRANCHES:
                        v.branches[n0["op"]] += 1
                    if op == "LDA" and n0["op"] in ("CMP",) and n0["mode"] == IMM:
                        v.cmp_imm[n0["arg"]] += 1
                    if op == "LDX" and n0["op"] == "CPX" and n0["mode"] == IMM:
                        v.cmp_imm[n0["arg"]] += 1
                    if op == "LDY" and n0["op"] == "CPY" and n0["mode"] == IMM:
                        v.cmp_imm[n0["arg"]] += 1
                    if op == "LDA" and n0["op"] in ("AND",) and n0["mode"] == IMM:
                        v.masks[n0["arg"]] += 1
                    if op == "LDA" and n0["op"] in ("ASL", "LSR", "ROL", "ROR") and n0["mode"] == ACC:
                        v.ops["shift_after_load"] += 1
                if op in ("CMP", "CPX", "CPY") and prev is not None and prev["mode"] == IMM and prev["op"] in ("LDA", "LDX", "LDY"):
                    v.cmp_imm[prev["arg"]] += 1
                if op in ("ADC", "SBC"):
                    v.arith += 1
                if op in ("LDX", "LDY"):
                    v.index_use += 1
                if op == "LDA" and nxt:
                    for n in nxt[:2]:
                        if n["op"] == "STA" and n["mode"] in (ABS, ABX, ABY) and n["arg"] >= 0xC000:
                            v.hw_out.add(A.hw_name(n["arg"], True) or "hw$%04X" % n["arg"])
                            break
            if op == "BIT":
                v.masks["BIT"] += 1
                if nxt and nxt[0]["op"] in BRANCHES:
                    v.branches[nxt[0]["op"]] += 1
            if op in ("INC", "DEC"):
                if nxt and nxt[0]["op"] in BRANCHES:
                    v.branches[nxt[0]["op"]] += 1
        # hardware reads stored into a variable: LDA hw / STA var
        for k, i in enumerate(body):
            if i["op"] in ("LDA", "LDX", "LDY") and i["mode"] in (ABS, ABX, ABY) and i["arg"] >= 0xC000 and k + 1 < len(body):
                n = body[k + 1]
                if n["op"] in STORE_OPS and n["mode"] in (ZP, ABS) and n["arg"] < 0x4000 and n["addr"] == i["addr"] + i["len"]:
                    get(n["arg"]).hw_in.add(A.hw_name(i["arg"], False) or "hw$%04X" % i["arg"])
    return vs


def context_sets(fj, sig):
    tails = defaultdict(set)
    for s, d in fj["tail_calls"]:
        tails[s].add(d)
    main = reach(START, sig, tails)
    kbd = reach(0x85E5, sig, tails, skip={0x8391, 0x8497})
    irq = set(kbd)
    for h in NMI_HANDLERS:
        irq |= reach(h, sig, tails)
    return main, kbd, irq, tails


FLAGISH = {0, 1, 0xFF, 0x80, 0x40, 0x7F, 0x02}


def classify(v, ctx):
    """Roles of one variable, each (tag, evidence)."""
    roles = []
    n_read = sum(v.ops[o] for o in READ_OPS)
    n_store = sum(v.ops[o] for o in STORE_OPS)
    inc, dec = v.ops["INC"], v.ops["DEC"]
    if v.ptr or v.addr - 1 in ctx["ptr_lo"]:
        which = "pointer low byte" if v.ptr else "pointer high byte"
        roles.append(("pointer", "%s: used with (zp),Y or (zp,X) %d time(s)" % (which, v.ptr) if v.ptr else "high byte of the pointer at $%02X" % (v.addr - 1)))
    if roles and roles[0][0] == "pointer":
        if inc or dec:
            roles.append(("pointer-stepped", "advanced with INC/DEC %d x (walks through data)" % (inc + dec)))
        return roles
    if v.indexed and not (v.ops["LDA"] + v.ops["STA"] + inc + dec):
        roles.append(("table", "base address of an indexed access (array in zero page or RAM)"))
    elif v.indexed:
        roles.append(("table", "also the base of an indexed access (%d)" % v.indexed))
    if v.hw_out and not v.ptr:
        roles.append(("hw-shadow", "value written to hardware %s" % "/".join(sorted(v.hw_out))))
    if v.hw_in:
        roles.append(("hw-readback", "stores a hardware read (%s)" % "/".join(sorted(v.hw_in))))
    if dec and (v.branches["BNE"] + v.branches["BEQ"] + v.branches["BPL"] + v.branches["BMI"]) and (v.imm_stores or v.copy_from):
        roles.append(("timer", "DEC %d x then branch on the result, reloaded from %s" % (dec, "constants %s" % ",".join("$%02X" % c for c in sorted(v.imm_stores)) if v.imm_stores else "another variable")))
    elif dec and not inc:
        roles.append(("counter-down", "decremented %d x" % dec))
    if inc and not dec:
        roles.append(("counter-up", "incremented %d x%s" % (inc, ", compared with %s" % ",".join("$%02X" % c for c in sorted(v.cmp_imm)) if v.cmp_imm else "")))
    if inc and dec:
        roles.append(("counter-updown", "incremented %d x and decremented %d x" % (inc, dec)))
    toggles = {m for (o, m) in v.modify if o == "EOR"}
    if toggles:
        roles.append(("toggle", "flipped with EOR #%s and stored back (%d x)" % (",".join("$%02X" % m for m in sorted(toggles)), sum(c for (o, _), c in v.modify.items() if o == "EOR"))))
    bits = {(o, m) for (o, m) in v.modify if o in ("AND", "ORA")}
    if bits:
        roles.append(("bit-set/clear", "bits changed with %s" % ",".join("%s #$%02X" % b for b in sorted(bits))))
    steps = {(o, m) for (o, m) in v.modify if o in ("ADC", "SBC")}
    if steps:
        roles.append(("stepped-by-constant", "adjusted with %s" % ",".join("%s #$%02X" % b for b in sorted(steps))))
    if v.arith and not v.ptr:
        roles.append(("accumulator", "used as an operand of ADC/SBC %d x" % v.arith))
    if v.index_use and not v.ptr:
        roles.append(("index-source", "loaded into X or Y %d x (index, loop bound or object selector)" % v.index_use))
    vals = set(v.imm_stores)
    if (vals <= FLAGISH and (vals or toggles)) and len(vals) <= 3 and not inc and not dec and not v.arith and not steps:
        roles.append(("flag", "set to %s%s; read %d x%s" % (",".join("$%02X" % c for c in sorted(vals)) or "none directly", " and toggled" if toggles else "", n_read,
                                                                   " (tested with %s)" % ",".join(sorted(k for k in v.branches)) if v.branches else "")))
    elif len(vals) >= 3 and not inc and not dec:
        roles.append(("state/mode", "set to %d different constants (%s)%s" % (len(vals), ",".join("$%02X" % c for c in sorted(vals)[:6]),
                                                                           ", compared with %s" % ",".join("$%02X" % c for c in sorted(v.cmp_imm)[:5]) if v.cmp_imm else "")))
    elif v.cmp_imm and not (inc or dec):
        roles.append(("compared", "compared with %s" % ",".join("$%02X" % c for c in sorted(v.cmp_imm)[:6])))
    if v.masks and not any(r[0] == "flag" for r in roles):
        roles.append(("bit-field", "bit-tested with %s" % ",".join(("BIT" if k == "BIT" else "$%02X" % k) for k in sorted(v.masks, key=str)[:4])))
    return roles


# ------------------------------------------------------------------------------------------------ whole-program analysis
def analyse(rom):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, live_needed, live_max = C.analyse(rom)
    # the start-up loop `LDX #$20 / STA $00,X / INX / BNE` ($8408-$840F, verified in the simulator) defines zero page $20-$FF; the generic
    # instruction effects only know it as an indexed (may) store, so its kill is added by hand and the liveness recomputed
    clr = by_addr[CLEAR_LOOP_STORE]
    assert clr["op"] == "STA" and clr["mode"] == ZPX and clr["arg"] == 0
    clr["must"] = set(clr["must"]) | {"z:%04X" % a for a in range(0x20, 0x100)}
    live_needed, _ = C.liveness(ins, by_addr, call_sites, tail_to, False)
    # reads of game zero page on the straight start-up path before the clear loop (callees included): must be empty
    pre = [i for i in ins if START <= i["addr"] < CLEAR_LOOP_STORE]
    pre_reads = set()
    for i in pre:
        pre_reads |= {t for t in i["uses"] if t.startswith(("z:", "a:"))}
        if i["kind"] == "jsr":
            pre_reads |= {t for t in sig[i["target"]]["reads"] if t.startswith(("z:", "a:"))}
    pre_reads = {int(t[2:], 16) for t in pre_reads if 0x20 <= int(t[2:], 16) < 0x100}
    vs = scan(ins)
    main, kbd, irq, tails = context_sets(fj, sig)
    z = lambda t: int(t[2:], 16)
    head = {z(t) for t in live_needed[MAIN_LOOP] if t.startswith("z:")}
    need_at, need_max = defaultdict(set), defaultdict(set)
    for e, s in sig.items():
        for t in s["mem_in"]:
            if t.startswith("z:"):
                need_at[z(t)].add(e)
        for t in s["mem_in_max"]:
            if t.startswith("z:"):
                need_max[z(t)].add(e)
    # stores through arrays: a variable inside [base, base+256) may be written by them
    array_bases = sorted({int(t[2:], 16) for i in ins for t in i["may"] if t.startswith("a:")})
    ptr_lo = {a for a, v in vs.items() if v.ptr}
    ctx = {"ptr_lo": ptr_lo}
    main_only = main - irq
    init_funcs = set()
    for e in (START, 0x8391):
        for i in ins:
            if i["func"] == e and i["kind"] == "jsr":
                init_funcs |= reach(i["target"], sig, tails)
    main_phase = set()
    for i in ins:
        if i["func"] == 0x8497 and i["kind"] == "jsr":
            main_phase |= reach(i["target"], sig, tails)
    rows = {}
    for a, v in sorted(vs.items()):
        if not var_ok(a):
            continue
        roles = classify(v, ctx)
        irq_w, irq_r = v.writers & irq, v.readers & irq
        mn_w, mn_r = v.writers & main_only, v.readers & main_only
        iface = bool((irq_w and (mn_r | mn_w)) or (mn_w and irq_r))
        console = a in A.OS_ZP or a in A.OS_VECTORS or (a - 1) in A.OS_VECTORS
        written_by_array = any(b <= a < b + 0x100 for b in array_bases)
        if console:
            cls = "C console"
        elif v.indexed:
            cls = "T table"
        elif not v.writers and not v.ptr:
            cls = "R read-only"
        elif not v.readers:
            cls = "W write-only"
        elif a in head or iface or irq_r:
            cls = "G1 persistent"
        elif need_at[a]:
            cls = "G2 communication"
        elif len(v.funcs()) >= 2:
            cls = "L2 shared scratch"
        else:
            cls = "L1 private scratch"
        init_only = bool(v.writers) and v.writers <= (init_funcs | {START, 0x8391})
        rows[a] = {"v": v, "cls": cls, "roles": roles, "iface": iface, "irq_w": irq_w, "irq_r": irq_r, "main_w": mn_w, "main_r": mn_r,
                   "head": a in head, "need": need_at[a], "need_max": need_max[a], "array_written": written_by_array,
                   "init_only": init_only, "in_main_phase": bool(v.funcs() & main_phase)}
    return {"fj": fj, "cfg": cfg, "ins": ins, "sig": sig, "fe": fe, "vs": vs, "rows": rows, "head": head, "pre_clear_reads": pre_reads,
            "main": main, "kbd": kbd, "irq": irq, "init_funcs": init_funcs, "main_phase": main_phase, "array_bases": array_bases,
            "live_needed": live_needed, "call_sites": call_sites, "tails": tails}


def known_role_checks(R):
    """Does the classifier agree with the roles established by earlier steps? Each (name, ok)."""
    rows = R["rows"]
    tags = lambda a: {t for t, _ in rows[a]["roles"]} if a in rows else set()
    cls = lambda a: rows[a]["cls"] if a in rows else None
    return [
        ("FrameWait $4A is a flag shared with the interrupt handler (F-089: set to $FF, cleared by the VBI handler)", "flag" in tags(0x4A) and rows[0x4A]["iface"]),
        ("VblCount $4B is an up-counter written by an interrupt handler (F-087)", "counter-up" in tags(0x4B) and bool(rows[0x4B]["irq_w"])),
        ("DliStep $20 is a counter used by the interrupt handlers (F-087)", bool(tags(0x20) & {"counter-up", "counter-updown"})),
        ("KeyEvents $F3 is an up-counter (F-087)", "counter-up" in tags(0xF3)),
        ("InPtr $44 and OutPtr $46 are pointers (F-084)", "pointer" in tags(0x44) and "pointer" in tags(0x46)),
        ("DliColour1/2 $53/$54 are shadows that are stored to hardware (F-087)", "hw-shadow" in tags(0x53) and "hw-shadow" in tags(0x54)),
        ("KeyCode $F1 is written by the keyboard handler and read by the main flow (F-087)", cls(0xF1) == "G1 persistent" and bool(rows[0xF1]["irq_w"]) and bool(rows[0xF1]["main_r"])),
        ("the menu variables $21, $22, $23 and the pause flag $79 are persistent state (F-150 to F-153)", all(cls(a) == "G1 persistent" for a in (0x21, 0x22, 0x23, 0x79))),
        ("the console shadow registers are classified as console variables", all(cls(a) == "C console" for a in (0x08, 0x0C))),
    ]


def role_text(row):
    return "; ".join("%s (%s)" % r for r in row["roles"])


def short_roles(row):
    return ",".join(t for t, _ in row["roles"]) or "-"


def fmt_funcs(fs, n=4):
    fs = sorted(fs)
    return " ".join("%04X" % f for f in fs[:n]) + (" +%d" % (len(fs) - n) if len(fs) > n else "")


def make_ram(rng, style):
    """Random RAM image for the simulator: style 0 uniform bytes, 1 small values (0-15), 2 mostly zero with a few random bytes."""
    if style == 0:
        ram = {a: rng.randrange(256) for a in range(0x400)}
    elif style == 1:
        ram = {a: rng.randrange(16) for a in range(0x400)}
    else:
        ram = {a: (rng.randrange(256) if rng.random() < 0.08 else 0) for a in range(0x400)}
    ram.update({a: rng.randrange(256) if style == 0 else rng.randrange(8) for a in range(0x400, 0x3400, 61)})
    return ram


# ------------------------------------------------------------------------------------------------ Stage 42: dynamic test
def local_set(R):
    return {a for a, r in R["rows"].items() if r["cls"].startswith("L")}


def validate_locals(rom, R, trials=9, seed=11, only=None):
    """Run each function with each of its local variables flipped; the function's registers and its writes outside the local
    variables must not change. Returns (functions tested, variables tested, problems)."""
    sig = R["sig"]
    L = local_set(R)
    rng = random.Random(seed)
    tested_f, tested_v, problems = 0, set(), []
    for e in sorted(sig):
        s = sig[e]
        if s["sed"] or s["kind"] == "root" or (only and e not in only):
            continue
        touched = {int(t[2:], 16) for t in s["reads"] + s["writes"] if t.startswith("z:")} & L
        if not touched:
            continue
        obs = [k for k in ("A", "X", "Y", "C", "Z", "N", "V") if k in set(s["outputs"]) | set(s["clobbers"])]

        def outputs(res):
            return (tuple(res.regs[k] for k in obs), tuple(sorted((a, v) for a, v in res.writes.items() if a not in L)))
        ran = False
        for _ in range(trials):
            regs = {k: rng.randrange(256) for k in "AXY"}
            flags = {k: rng.randrange(2) for k in "CZNV"}
            ram = make_ram(rng, _ % 3)
            hv = rng.randrange(256)
            base = S.run(rom, e, regs, flags, ram, hw_value=hv, max_steps=3000)
            if not base.ok:
                continue
            ran = True
            ref = outputs(base)
            for a in sorted(touched):
                r2 = dict(ram)
                r2[a] = (r2.get(a, 0) ^ 0x5A) & 0xFF
                res = S.run(rom, e, regs, flags, r2, hw_value=hv, max_steps=3000)
                tested_v.add(a)
                if res.ok and outputs(res) != ref:
                    problems.append((e, a))
        tested_f += ran
    return tested_f, len(tested_v), sorted(set(problems))


# ------------------------------------------------------------------------------------------------ Stage 43: registers
IDX_MODES = {ZPX: "X", ABX: "X", IZX: "X", ZPY: "Y", ABY: "Y", IZY: "Y"}
MODE_NAMES = {ZPX: "zp,X", ABX: "abs,X", IZX: "(zp,X)", ZPY: "zp,Y", ABY: "abs,Y", IZY: "(zp),Y"}


def register_usage(R):
    ins, sig, live = R["ins"], R["sig"], R["live_needed"]
    per = defaultdict(lambda: {"A": Counter(), "X": Counter(), "Y": Counter()})
    glob = {"A": Counter(), "X": Counter(), "Y": Counter()}
    modes = {"X": Counter(), "Y": Counter()}

    def add(f, r, tag):
        per[f][r][tag] += 1
        glob[r][tag] += 1
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    loops, chain = Counter(), Counter()
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            op, mode = i["op"], i["mode"]
            nxt = body[k + 1] if k + 1 < len(body) else None
            if op in ("LDA", "LDX", "LDY"):
                add(f, op[2], "load-imm" if mode == IMM else "load-mem")
            elif op in ("STA", "STX", "STY"):
                add(f, op[2], "store")
            elif op in ("TAX", "TAY", "TXA", "TYA"):
                add(f, op[1], "transfer-from")
                add(f, op[2], "transfer-to")
            elif op in ("TSX", "TXS"):
                add(f, "X", "stack-pointer")
            elif op in ("INX", "DEX", "INY", "DEY"):
                add(f, op[2], "step")
                if nxt is not None and nxt["op"] in BRANCHES:
                    add(f, op[2], "step-and-test")
                if nxt is not None and nxt["kind"] == "cond" and nxt["target"] < nxt["addr"]:
                    loops[op] += 1
            elif op in ("CPX", "CPY"):
                add(f, op[2], "compare")
                if nxt is not None and nxt["kind"] == "cond" and nxt["target"] < nxt["addr"]:
                    loops["loop test " + op] += 1
            elif op in ("PHA", "PLA"):
                add(f, "A", "stack")
            elif op in ("ADC", "SBC"):
                add(f, "A", "arith")
                pre = [b["op"] for b in body[max(0, k - 3):k]]
                if (op == "ADC" and "CLC" not in pre) or (op == "SBC" and "SEC" not in pre):
                    chain[op] += 1
            elif op in ("AND", "ORA", "EOR", "BIT"):
                add(f, "A", "logic")
            elif op == "CMP":
                add(f, "A", "compare")
            elif op in ("ASL", "LSR", "ROL", "ROR") and mode == ACC:
                add(f, "A", "shift")
            if mode in IDX_MODES:
                r = IDX_MODES[mode]
                add(f, r, "indexes")
                modes[r][MODE_NAMES[mode]] += 1
    carried = Counter()
    for i in ins:
        if i["kind"] == "jsr":
            after = live.get(i["addr"] + 3, set())
            for r in "AXY":
                if r in after and r in sig[i["target"]]["preserved"]:
                    carried[r] += 1
    roles = {}
    for e in sorted(sig):
        s = sig[e]
        row = {}
        for r in "AXY":
            c = per[e][r]
            tags = []
            ptr = r == "Y" and any(i["mode"] == IZY for i in by_func[e])
            if ptr:
                tags.append("pointer-offset")
            if c["indexes"] and not (ptr and c["indexes"] == sum(1 for i in by_func[e] if i["mode"] == IZY)):
                tags.append("index")
            if c["step-and-test"] or (c["step"] and c["compare"]):
                tags.append("counter")
            elif c["step"]:
                tags.append("stepped")
            if r == "A":
                for key, tag in (("arith", "arithmetic"), ("logic", "logic"), ("shift", "shifts"), ("compare", "compares"), ("stack", "saved-on-stack")):
                    if c[key]:
                        tags.append(tag)
                if not tags and (c["load-imm"] or c["load-mem"] or c["store"]):
                    tags.append("data-mover")
            else:
                if c["load-imm"] and not tags:
                    tags.append("constant")
                if c["load-mem"] and not tags:
                    tags.append("loaded")
                if c["store"] and not tags:
                    tags.append("stored")
            if r in s["params"]:
                tags.append("parameter")
            if r in s["outputs"]:
                tags.append("result")
            if r in s["preserved"]:
                tags.append("untouched")
            row[r] = tags or ["unused"]
        roles[e] = row
    return {"per": per, "glob": glob, "modes": modes, "loops": loops, "chain": chain, "carried": carried, "roles": roles}


def validate_preserved(rom, R, trials=6, seed=5):
    """Dynamic test of 'register untouched': run each function with random inputs; every register the analysis calls preserved
    must come back unchanged. Returns (functions tested, problems)."""
    sig = R["sig"]
    rng = random.Random(seed)
    tested, problems = 0, []
    for e in sorted(sig):
        s = sig[e]
        if s["sed"] or s["kind"] == "root" or not set(s["preserved"]) & set("AXY"):
            continue
        ran = False
        for _ in range(trials):
            regs = {k: rng.randrange(256) for k in "AXY"}
            flags = {k: rng.randrange(2) for k in "CZNV"}
            ram = make_ram(rng, _ % 3)
            res = S.run(rom, e, regs, flags, ram, hw_value=rng.randrange(256), max_steps=3000)
            if not res.ok:
                continue
            ran = True
            for r in s["preserved"]:
                if r in "AXY" and res.regs[r] != regs[r]:
                    problems.append((e, r))
        tested += ran
    return tested, sorted(set(problems))


def mutate_rom(rom, addr, new):
    off = addr - 0x6000
    b = bytearray(rom)
    b[off:off + len(new)] = bytes(new)
    return bytes(b)


def mutation_tests(rom, R, limit=12):
    """Break the ROM so that scratch variables carry values across function entries or a register is no longer preserved; the
    dynamic tests (run with the classification of the ORIGINAL rom) must notice. Returns a list of (name, detected)."""
    out = []
    # 1. remove the store that defines a scratch variable (STA zp -> NOP NOP)
    L = local_set(R)
    cands = []
    for i in R["ins"]:
        if i["op"] == "STA" and i["mode"] == ZP and i["arg"] in L and R["rows"][i["arg"]]["cls"] == "L1 private scratch":
            cands.append(i)
    detected, tried = 0, 0
    picked, per_func = [], Counter()
    for i in cands:      # at most 3 mutations per function so that every function with scratch variables is tried
        if per_func[i["func"]] < 3:
            per_func[i["func"]] += 1
            picked.append(i)
    for i in picked:
        m = mutate_rom(rom, i["addr"], [0xEA, 0xEA])
        _, _, probs = validate_locals(m, R, trials=3, only={i["func"]} | {e for e, s in R["sig"].items() if i["func"] in s["callees"]})
        tried += 1
        detected += bool(probs)
    out.append(("removing the defining store of a private scratch variable is detected by the flip test (%d of %d mutations)" % (detected, tried), detected >= 2 and detected >= tried // 4))
    # 2. a function that never touches Y starts changing it (LDA #imm -> LDY #imm)
    sig = R["sig"]
    detected, tried = 0, 0
    for i in R["ins"]:
        s = sig[i["func"]]
        if i["op"] == "LDA" and i["mode"] == IMM and "Y" in s["preserved"] and s["kind"] != "root" and not s["sed"] and tried < limit:
            m = mutate_rom(rom, i["addr"], [0xA0, i["arg"]])
            tested, probs = validate_preserved(m, R, trials=4)
            tried += 1
            detected += bool(probs)
    out.append(("making a function that preserves Y change it is detected by the preserved-register test (%d of %d mutations)" % (detected, tried), tried > 0 and detected >= tried // 2))
    # 3. the classifier: removing the INC of a counter / the EOR of a toggle changes the role
    for name, addr_of, tag in (("INC of VblCount $4B", [i for i in R["ins"] if i["op"] == "INC" and i["mode"] == ZP and i["arg"] == 0x4B], "counter-up"),
                               ("EOR #$FF of the pause flag $79", [i for i in R["ins"] if i["op"] == "EOR" and i["mode"] == IMM and i["arg"] == 0xFF and 0x85E5 <= i["addr"] < 0x8650], "toggle")):
        ok = False
        if addr_of:
            i = addr_of[0]
            m = mutate_rom(rom, i["addr"], [0xEA] * i["len"])
            R2 = analyse(m)
            var = 0x4B if tag == "counter-up" else 0x79
            ok = tag in {t for t, _ in R["rows"][var]["roles"]} and tag not in {t for t, _ in R2["rows"][var]["roles"]}
        out.append(("removing the %s changes the inferred role" % name, ok))
    return out


def report(rom, out):
    R = analyse(rom)
    rows, sig = R["rows"], R["sig"]
    cnt = Counter(r["cls"] for r in rows.values())
    zp = [a for a in rows if a < 0x100]
    print("== Stage 41: global variables ==")
    print("directly addressed variables: %d (zero page %d, other RAM %d); buffers and tables (indexed or block accessed) are not variables" % (len(rows), len(zp), len(rows) - len(zp)))
    print("classes: " + ", ".join("%s %d" % kv for kv in sorted(cnt.items())))
    g1 = [a for a, r in rows.items() if r["cls"] == "G1 persistent"]
    roles = Counter(t for a in g1 for t, _ in rows[a]["roles"])
    print("persistent state: %d variables; inferred roles: %s" % (len(g1), dict(roles.most_common())))
    print("  live at the top of the main loop (value kept between frames): %d; shared between interrupt handlers and the main flow: %d; read by an interrupt handler: %d" % (
        sum(1 for a in g1 if rows[a]["head"]), sum(1 for a in g1 if rows[a]["iface"]), sum(1 for a in g1 if rows[a]["irq_r"])))
    many = sorted(g1, key=lambda a: -len(rows[a]["v"].funcs()))[:10]
    print("  most widely shared: " + ", ".join("%s (%d functions)" % (name_of(a), len(rows[a]["v"].funcs())) for a in many))
    inits = [a for a in g1 if rows[a]["init_only"]]
    print("  written only during start-up (configuration set once): %d: %s" % (len(inits), " ".join(hex4(a) for a in inits)))
    print("interrupt interface (written on one side, used on the other): " + " ".join(name_of(a) for a in sorted(a for a, r in rows.items() if r["iface"])))
    print("inter-function communication variables (value enters a function but is not kept across frames): " + " ".join(name_of(a) for a in sorted(a for a, r in rows.items() if r["cls"] == "G2 communication")))
    print("write-only in the reached code (read by the firmware/hardware or by unreached code): %d: %s" % (cnt["W write-only"], " ".join(name_of(a) for a in sorted(a for a, r in rows.items() if r["cls"] == "W write-only"))))
    ro = sorted(a for a, r in rows.items() if r["cls"] == "R read-only")
    print("read-only in the reached code: %d: %s" % (len(ro), " ".join(name_of(a) + ("*" if rows[a]["array_written"] else "") for a in ro)))
    print("  (* = lies inside the range of an indexed store, so it may be written through an array)")
    tabs = sorted(a for a, r in rows.items() if r["cls"] == "T table")
    print("zero-page and low-RAM tables (a direct access plus indexed accesses with the same base; arrays are Stage 47): %d: %s" % (len(tabs), " ".join(name_of(a) for a in tabs)))
    print("start-up: the loop at $8408-$840F clears zero page $20-$FF (224 bytes) on every start and restart; game zero-page variables read before that loop: %s" % (
        " ".join(hex4(a) for a in sorted(R["pre_clear_reads"])) or "none"))
    print("  so every game zero-page variable starts at 0 unless start-up code sets it; the console variables $00-$1F and the RAM bytes $04C0, $04C1, $202B, $2048 are not cleared by it")
    pairs = sorted(a for a, v in R["vs"].items() if v.ptr)
    print("zero-page pointers (%d): %s" % (len(pairs), " ".join("%s%s" % (hex4(a), "(%s)" % A.ram_name(a) if A.ram_name(a) else "") for a in pairs)))
    print("\n== Stage 42: local (scratch) variables ==")
    l1 = sorted(a for a, r in rows.items() if r["cls"] == "L1 private scratch")
    l2 = sorted(a for a, r in rows.items() if r["cls"] == "L2 shared scratch")
    print("private scratch (one function, defined before use): %d: %s" % (len(l1), " ".join(name_of(a) for a in l1)))
    print("shared scratch (several functions each treat it as their own local): %d" % len(l2))
    for a in sorted(l2, key=lambda a: -len(rows[a]["v"].funcs())):
        print("  %-12s %d functions: %s" % (name_of(a), len(rows[a]["v"].funcs()), fmt_funcs(rows[a]["v"].funcs(), 8)))
    per_f = Counter()
    for a in l1 + l2:
        for f in rows[a]["v"].funcs():
            per_f[f] += 1
    print("functions that use at least one scratch variable: %d of %d; most: %s" % (len(per_f), len(sig), ", ".join("$%04X (%d)" % kv for kv in per_f.most_common(6))))
    pha = sorted({i["func"] for i in R["ins"] if i["op"] in ("PHA", "PHP")})
    print("stack locals: none (the only pushes are register saves in %s); no stack frames" % " ".join("$%04X" % f for f in pha))
    tf, tv, probs = validate_locals(rom, R)
    print("dynamic flip test: %d functions, %d scratch variables, %d leaks" % (tf, tv, len(probs)))
    print("\n== Stage 43: register usage ==")
    U = register_usage(R)
    g = U["glob"]
    for r in "AXY":
        print("%s: %s" % (r, ", ".join("%s %d" % kv for kv in g[r].most_common())))
    print("indexed addressing: X %s; Y %s" % (dict(U["modes"]["X"].most_common()), dict(U["modes"]["Y"].most_common())))
    print("loops closed by a register step or compare: %s" % dict(U["loops"].most_common()))
    print("carry chains (ADC without CLC / SBC without SEC nearby = multi-byte arithmetic): %s" % dict(U["chain"]))
    print("registers carried across calls (live after a JSR and preserved by the callee): %s of %d call sites" % (dict(U["carried"]), sum(1 for i in R["ins"] if i["kind"] == "jsr")))
    for r in "AXY":
        c = Counter(t for e in U["roles"] for t in U["roles"][e][r])
        print("functions by role of %s: %s" % (r, dict(c.most_common())))
    tp, probs = validate_preserved(rom, R)
    print("dynamic test of preserved registers: %d functions, %d violations" % (tp, len(probs)))
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "variables.csv"), "w", newline="") as f:
        f.write("address,name,class,roles,readers,writers,iface,live_at_main_loop,stored_constants,compared_with,evidence\n")
        for a in sorted(rows):
            r = rows[a]
            v = r["v"]
            f.write("%s,%s,%s,\"%s\",%d,%d,%s,%s,\"%s\",\"%s\",\"%s\"\n" % (hex4(a), name_of(a), r["cls"], short_roles(r), len(v.readers), len(v.writers), "yes" if r["iface"] else "no",
                                                                           "yes" if r["head"] else "no", " ".join("$%02X" % c for c in sorted(v.imm_stores)),
                                                                           " ".join("$%02X" % c for c in sorted(v.cmp_imm)), role_text(r).replace('"', "'")))
    with open(os.path.join(out, "registers.csv"), "w", newline="") as f:
        f.write("function,A,X,Y\n")
        for e in sorted(U["roles"]):
            f.write("$%04X,%s\n" % (e, ",".join("\"%s\"" % "+".join(U["roles"][e][r]) for r in "AXY")))
    return R, U


def doc_tables(rom):
    R = analyse(rom)
    rows = R["rows"]
    lines = []
    for title, pred in (("Persistent state (G1)", lambda r: r["cls"] == "G1 persistent"), ("Inter-function communication (G2)", lambda r: r["cls"] == "G2 communication"),
                        ("Private and shared scratch (L1, L2)", lambda r: r["cls"].startswith("L")), ("Write-only and read-only in the reached code (W, R)", lambda r: r["cls"][0] in "WR"),
                        ("Console variables used by the game (C)", lambda r: r["cls"] == "C console")):
        lines.append("### %s" % title)
        lines.append("| Address | Name | Functions | Roles (evidence) |")
        lines.append("|---|---|---|---|")
        for a in sorted(rows):
            r = rows[a]
            if not pred(r):
                continue
            v = r["v"]
            nm = A.ram_name(a)
            lines.append("| `%s` | %s | %d (r %d, w %d)%s | %s |" % (hex4(a), "`%s`" % nm if nm else "", len(v.funcs()), len(v.readers), len(v.writers), " if" if r["iface"] else "",
                                                                    role_text(r) or "-"))
        lines.append("")
    return "\n".join(lines)


def show(rom, a):
    R = analyse(rom)
    if a not in R["rows"]:
        print("no variable at %s" % hex4(a))
        return 1
    r = R["rows"][a]
    v = r["v"]
    print("%s %s  class %s" % (hex4(a), name_of(a), r["cls"]))
    print("  roles: %s" % (role_text(r) or "-"))
    print("  ops: %s; stored constants: %s; compared with: %s; branches: %s; modify: %s" % (dict(v.ops), dict(v.imm_stores), dict(v.cmp_imm), dict(v.branches), dict(v.modify)))
    print("  readers: %s | writers: %s | handlers write: %s read: %s | main-flow write: %s read: %s" % (fmt_funcs(v.readers, 8), fmt_funcs(v.writers, 8), fmt_funcs(r["irq_w"]), fmt_funcs(r["irq_r"]),
                                                                                                          fmt_funcs(r["main_w"]), fmt_funcs(r["main_r"])))
    print("  live at main loop: %s; needed at entry of: %s; copies from %s to %s; hardware out %s in %s" % (r["head"], fmt_funcs(r["need"], 8), [hex4(x) for x in sorted(v.copy_from)],
                                                                                                         [hex4(x) for x in sorted(v.copy_to)], sorted(v.hw_out), sorted(v.hw_in)))
    print("  sites: %s" % " ".join("%04X" % x for x in v.sites[:16]))
    return 0


def check(rom):
    R = analyse(rom)
    rows = R["rows"]
    results = list(known_role_checks(R))
    U = register_usage(R)
    ins = R["ins"]
    # completeness: every directly addressed variable has exactly one class
    direct = {i["arg"] for i in ins if i["mode"] in (ZP, ABS) and i["arg"] < 0x4000 and var_ok(i["arg"])}
    results.append(("every directly addressed variable is classified exactly once (%d variables)" % len(direct), direct <= set(rows)))
    results.append(("the classes partition the variables", sum(Counter(r["cls"] for r in rows.values()).values()) == len(rows)))
    # consistency with the interrupt interface of Step 23
    import relations as RL
    rl = RL.analyse(rom)
    older = {int(t[2:], 16) for t in rl["iface"] if int(t[2:], 16) in rows}
    mine = {a for a, r in rows.items() if r["iface"] or r["irq_r"] or r["irq_w"]}
    results.append(("every interrupt-interface variable of Step 23 (%d) is persistent or console state here" % len(older), all(rows[a]["cls"] in ("G1 persistent", "C console", "W write-only") for a in older) and older <= mine))
    # pointers: both bytes are accessed
    ptrs = [a for a, v in R["vs"].items() if v.ptr]
    results.append(("every zero-page pointer has an accessed high byte (%d pointers)" % len(ptrs), all((a + 1) in R["vs"] for a in ptrs)))
    # scratch variables are never persistent or interface by definition
    results.append(("scratch variables are never live at the top of the main loop and never shared with a handler", all(not r["head"] and not r["iface"] and not r["irq_r"] for r in rows.values() if r["cls"].startswith("L"))))
    # register accounting
    ops = Counter(i["op"] for i in ins)
    g = U["glob"]
    results.append(("register accounting: LDA/LDX/LDY counts match the instruction list", g["A"]["load-imm"] + g["A"]["load-mem"] == ops["LDA"] and g["X"]["load-imm"] + g["X"]["load-mem"] == ops["LDX"]
                    and g["Y"]["load-imm"] + g["Y"]["load-mem"] == ops["LDY"]))
    results.append(("register accounting: stores and transfers match", g["A"]["store"] == ops["STA"] and g["X"]["store"] == ops["STX"] and g["Y"]["store"] == ops["STY"]
                    and g["A"]["transfer-to"] + g["X"]["transfer-to"] + g["Y"]["transfer-to"] == ops["TAX"] + ops["TAY"] + ops["TXA"] + ops["TYA"]))
    results.append(("register accounting: INX/DEX/INY/DEY and compares match", g["X"]["step"] == ops["INX"] + ops["DEX"] and g["Y"]["step"] == ops["INY"] + ops["DEY"]
                    and g["X"]["compare"] == ops["CPX"] and g["Y"]["compare"] == ops["CPY"] and g["A"]["compare"] == ops["CMP"]))
    results.append(("no game zero-page variable is read on the start-up path before the clearing loop", not R["pre_clear_reads"]))
    rng = random.Random(3)
    ram0 = {a: rng.randrange(1, 256) for a in range(0x400)}
    clr = S.run(rom, 0x8408, {"A": 0x55, "X": 0x77, "Y": 0}, {}, ram0, max_steps=4000, stop_at={0x8411})
    results.append(("simulator: the loop at $8408 writes zero to exactly $0020-$00FF", clr.ok and clr.writes == {a: 0 for a in range(0x20, 0x100)}))
    tf, tv, probs = validate_locals(rom, R)
    results.append(("dynamic flip test: no scratch variable leaks into a function's results (%d functions, every one of the %d scratch variables flipped)" % (tf, len(local_set(R))), not probs and tv == len(local_set(R))))
    tp, pp = validate_preserved(rom, R)
    results.append(("dynamic test: every register called preserved comes back unchanged (%d functions)" % tp, not pp and tp >= 20))
    for name, ok in mutation_tests(rom, R):
        results.append((name, ok))
    bad = [n for n, ok in results if not ok]
    for n, ok in results:
        print("%-4s %s" % ("PASS" if ok else "FAIL", n))
    print("RESULT:", "all invariants hold" if not bad else "%d INVARIANTS FAILED" % len(bad))
    return 0 if not bad else 1


def main(argv):
    path, out, mode, arg = "Pac-Man.a52", os.path.join("analysis", "db"), "report", None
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
        elif a == "--show":
            mode, arg = "show", int(argv[i + 1], 16)
            i += 1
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
    if mode == "show":
        return show(rom, arg)
    report(rom, out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
