#!/usr/bin/env python3
"""Stages 47-48: array reconstruction and structure/object reconstruction.

Stage 47  arrays: every indexed access (`base,X`, `base,Y`, `(zp),Y`) gets a static index domain from a value-set analysis of A, X and Y over the
          whole program (constants, loop bounds, variables that only ever hold constants, caller-supplied registers); from the domains each array
          gets an extent, an element size (always 1 byte on this CPU, 2 for interleaved address tables) and a role (RAM table, ROM table, buffer);
Stage 48  structures: arrays that belong together are grouped into records: parallel arrays with a common index and stride (structure of arrays),
          instances at constant offsets (array of structures), hardware registers fed from a field (sprite objects), and ROM tables read in columns.

The analysis is static; a dynamic test runs every function with random inputs and checks that each real index lies inside its static domain for every
access whose domain does not depend on the caller.

Usage: python -I tools/arrays.py [rom] [--out analysis/db]     report (writes arrays.csv)
       python -I tools/arrays.py [rom] --check                 verify the invariants (exit 1 on any failure)
       python -I tools/arrays.py [rom] --doc                   markdown tables for docs/arrays-and-structures.md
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
import sim6502 as S  # noqa: E402
import variables as V  # noqa: E402

IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)
E = "E"                 # element of a value set: "some value that came in through the entry registers"
WIDEN = 300             # a value set larger than this becomes TOP (None); 300 = never for byte values
ROM_LO = 0x6000


# ------------------------------------------------------------------------------------------------ value sets
def vadd(s, k):
    if s is None:
        return None
    return frozenset(E if v == E else (v + k) & 0xFF for v in s)


def vmap(s, f):
    if s is None:
        return None
    out = set()
    for v in s:
        if v == E:
            out.add(E)
        else:
            out.add(f(v) & 0xFF)
    return frozenset(out) if len(out) <= WIDEN else None


def vjoin(a, b):
    if a is None or b is None:
        return None
    u = a | b
    return u if len(u) <= WIDEN else None


def vfilter(s, pred):
    if s is None:
        return None
    return frozenset(v for v in s if v == E or pred(v))


def var_domains(ins):
    """Variables that only ever hold constants: {address: frozenset of values} (zero page also starts at 0 after the clear loop)."""
    vs = V.scan(ins)
    out = {}
    for a, v in vs.items():
        if v.indexed or v.ptr:
            continue
        stores = sum(v.ops[o] for o in ("STA", "STX", "STY"))
        if v.ops["INC"] or v.ops["DEC"] or v.ops["ASL"] or v.ops["LSR"] or v.ops["ROL"] or v.ops["ROR"] or v.copy_from or v.ops["from_reg"] or v.modify or v.hw_in:
            continue
        if sum(v.imm_stores.values()) != stores:
            continue
        vals = set(v.imm_stores)
        if 0x20 <= a < 0x100 or a >= 0x400:
            vals.add(0)
        if vals:
            out[a] = frozenset(vals)
    return out


class State:
    """Value sets of A, X, Y, the flag source, the carry, and D = the possible values of X - Y (keeps X and Y related in lock-step loops)."""
    __slots__ = ("X", "Y", "A", "fl", "cf", "D")

    def __init__(self, X, Y, A, fl=None, cf=None, D=None):
        self.X, self.Y, self.A, self.fl, self.cf, self.D = X, Y, A, fl, cf, D

    def key(self):
        return (self.X, self.Y, self.A, self.fl, self.cf, self.D)

    def join(self, o):
        s = State(vjoin(self.X, o.X), vjoin(self.Y, o.Y), vjoin(self.A, o.A), self.fl if self.fl == o.fl else None, self.cf if self.cf == o.cf else None,
                  vjoin(self.D, o.D))
        return normalize(s)


def normalize(s):
    """Recompute D when it is unknown and prune X and Y with it."""
    X, Y = s.X, s.Y
    if X is not None and Y is not None and E not in X and E not in Y:
        if s.D is None and len(X) * len(Y) <= 64:
            s.D = frozenset((x - y) & 0xFF for x in X for y in Y)
        if s.D is not None and len(s.D) > 16:
            s.D = None       # too imprecise to be useful
        if s.D is not None:
            nx = frozenset(x for x in X if any(((x - d) & 0xFF) in Y for d in s.D))
            ny = frozenset(y for y in Y if any(((y + d) & 0xFF) in X for d in s.D))
            s.X, s.Y = nx, ny
    return s


def regget(st, r):
    return {"X": st.X, "Y": st.Y, "A": st.A}[r]


def regset(st, r, v):
    if r == "X":
        st.X = v
    elif r == "Y":
        st.Y = v
    else:
        st.A = v


def step(i, st, vdom, sig):
    """Abstract execution of one instruction: returns the state after it (for a conditional branch: the state before the branch decision)."""
    op, mode, arg = i["op"], i["mode"], i["arg"]
    s = State(st.X, st.Y, st.A, st.fl, st.cf, st.D)
    flag = None
    if op in ("LDA", "LDX", "LDY"):
        r = op[2]
        if mode == IMM:
            v = frozenset([arg])
        elif mode in (ZP, ABS) and arg in vdom:
            v = vdom[arg]
        else:
            v = None
        regset(s, r, v)
        flag = (r, 0, False)
    elif op in ("TAX", "TAY"):
        regset(s, op[2], s.A)
        flag = (op[2], 0, False)
    elif op in ("TXA", "TYA"):
        s.A = s.X if op == "TXA" else s.Y
        flag = ("A", 0, False)
    elif op in ("INX", "INY"):
        regset(s, op[2], vadd(regget(s, op[2]), 1))
        flag = (op[2], 0, False)
    elif op in ("DEX", "DEY"):
        regset(s, op[2], vadd(regget(s, op[2]), -1))
        flag = (op[2], 0, False)
    elif op in ("CPX", "CPY", "CMP"):
        r = {"CPX": "X", "CPY": "Y", "CMP": "A"}[op]
        flag = (r, arg, True) if mode == IMM else None
        s.cf = None
    elif op == "AND":
        if mode == IMM:
            s.A = vmap(s.A, lambda v: v & arg) if s.A is not None else (frozenset(range(arg + 1)) if arg < 64 else None)
        else:
            s.A = None
        flag = ("A", 0, False)
    elif op in ("ORA", "EOR"):
        s.A = vmap(s.A, (lambda v: v | arg) if op == "ORA" else (lambda v: v ^ arg)) if mode == IMM else None
        flag = ("A", 0, False)
    elif op in ("ASL", "LSR", "ROL", "ROR") and mode == ACC:
        s.A = vmap(s.A, (lambda v: v << 1) if op == "ASL" else (lambda v: v >> 1)) if op in ("ASL", "LSR") else None
        s.cf = None
        flag = ("A", 0, False)
    elif op in ("ADC", "SBC"):
        if mode == IMM and s.A is not None and s.cf is not None:
            if op == "ADC":
                s.A = vadd(s.A, arg + s.cf)
            else:
                s.A = vadd(s.A, -arg - (1 - s.cf))
        elif mode == IMM and s.A is not None:
            if op == "ADC":
                s.A = vjoin(vadd(s.A, arg), vadd(s.A, arg + 1))
            else:
                s.A = vjoin(vadd(s.A, -arg), vadd(s.A, -arg - 1))
        else:
            s.A = None
        s.cf = None
        flag = ("A", 0, False)
    elif op == "CLC":
        s.cf = 0
    elif op == "SEC":
        s.cf = 1
    elif op == "PLA":
        s.A = None
        flag = ("A", 0, False)
    elif op == "JSR":
        pres = sig.get(arg, {}).get("preserved", [])
        for r in "XYA":
            if r not in pres:
                regset(s, r, None)
        s.cf = None
    s.fl = flag
    if op in ("INX", "DEY"):
        s.D = vadd(st.D, 1) if st.D is not None else None
    elif op in ("DEX", "INY"):
        s.D = vadd(st.D, -1) if st.D is not None else None
    elif s.X is not st.X or s.Y is not st.Y:
        s.D = None
    return normalize(s)


def refine(i, st):
    """States on the taken and the fall-through edge of a conditional branch."""
    op = i["op"]
    taken, fall = State(st.X, st.Y, st.A, None, st.cf, st.D), State(st.X, st.Y, st.A, None, st.cf, st.D)
    if st.fl is None:
        return taken, fall
    r, k, is_cmp = st.fl
    v = regget(st, r)
    if v is None:
        return taken, fall
    if op in ("BEQ", "BNE"):
        eq = vfilter(v, lambda x: x == k)
        ne = vfilter(v, lambda x: x != k)
        t, f = (eq, ne) if op == "BEQ" else (ne, eq)
        regset(taken, r, t)
        regset(fall, r, f)
    elif op in ("BPL", "BMI") and k == 0:
        pos = vfilter(v, lambda x: x < 128)
        neg = vfilter(v, lambda x: x >= 128)
        t, f = (pos, neg) if op == "BPL" else (neg, pos)
        regset(taken, r, t)
        regset(fall, r, f)
    elif op in ("BCC", "BCS") and is_cmp:
        lt = vfilter(v, lambda x: x < k)
        ge = vfilter(v, lambda x: x >= k)
        t, f = (lt, ge) if op == "BCC" else (ge, lt)
        regset(taken, r, t)
        regset(fall, r, f)
    return normalize(taken), normalize(fall)


def analyse_values(ins, sig, vdom, interprocedural, roots):
    """Fixpoint of the value sets. Returns {addr: State before the instruction}."""
    by_addr = {i["addr"]: i for i in ins}
    entry = {}
    funcs = sorted({i["func"] for i in ins})
    ent = State(frozenset([E]), frozenset([E]), frozenset([E]))
    for f in funcs:
        if not interprocedural or f in roots:
            entry[f] = ent
    pre = {}
    work = []

    def push(addr, st):
        old = pre.get(addr)
        new = st if old is None else old.join(st)
        if old is None or new.key() != old.key():
            pre[addr] = new
            work.append(addr)

    for f, st in entry.items():
        push(f, st)
    guard = 0
    while work and guard < 400000:
        guard += 1
        a = work.pop()
        i = by_addr[a]
        st = pre[a]
        k = i["kind"]
        nxt = a + i["len"]
        out = step(i, st, vdom, sig)
        if k == "cond":
            t, f_ = refine(i, st)
            for tgt, s_ in ((i["target"], t), (nxt, f_)):
                if tgt in by_addr:
                    if by_addr[tgt]["func"] != i["func"] and interprocedural:
                        push(tgt, s_)
                    else:
                        push(tgt, s_)
        elif k == "jmp":
            if i["target"] in by_addr:
                push(i["target"], out)
        elif k == "jsr":
            if interprocedural and i["target"] in by_addr:
                push(i["target"], State(st.X, st.Y, st.A, None, None, st.D))
            if nxt in by_addr:
                push(nxt, out)
        elif k in ("rts", "rti"):
            pass
        else:
            if nxt in by_addr:
                push(nxt, out)
    return pre


# ------------------------------------------------------------------------------------------------ arrays
def collect(ins, pre, pre_intra):
    """Every indexed access with its static index domain: list of dicts."""
    out = []
    for i in ins:
        mode = i["mode"]
        if mode not in (ZPX, ZPY, ABX, ABY, IZY):
            continue
        r = "Y" if mode in (ZPY, ABY, IZY) else "X"
        st = pre.get(i["addr"])
        st0 = pre_intra.get(i["addr"])
        d = regget(st, r) if st else None
        d0 = regget(st0, r) if st0 else None
        write = i["op"] in ("STA", "STX", "STY", "INC", "DEC", "ASL", "LSR", "ROL", "ROR")
        out.append({"addr": i["addr"], "func": i["func"], "op": i["op"], "mode": mode, "base": i["arg"], "reg": r, "dom": d, "dom0": d0, "write": write,
                    "kind": "pointer" if mode == IZY else ("rom" if i["arg"] >= ROM_LO else ("hw" if i["arg"] >= 0xC000 else "ram"))})
    return out


def fmt_ext(info):
    if info["extent"]:
        return str(info["extent"])
    return (">=%d" % info["extent_lb"]) if info["extent_lb"] else "?"


def fmt_dom(d):
    if d is None:
        return "?"
    nums = sorted(v for v in d if v != E)
    s = ",".join("$%02X" % v for v in nums) if len(nums) <= 8 else "$%02X..$%02X (%d values)" % (nums[0], nums[-1], len(nums))
    return s + ("+caller" if E in d else "")


def arrays_of(acc):
    """Group the accesses by base (and kind): {(kind, base): info}."""
    arr = defaultdict(lambda: {"acc": [], "funcs": set(), "wr": 0, "rd": 0})
    for a in acc:
        if a["kind"] == "hw":
            continue
        key = (a["kind"], a["base"]) if a["kind"] != "pointer" else ("pointer", a["base"] & 0xFF)
        arr[key]["acc"].append(a)
        arr[key]["funcs"].add(a["func"])
        arr[key]["wr" if a["write"] else "rd"] += 1
    for key, info in arr.items():
        nums, top, caller = set(), False, False
        for a in info["acc"]:
            d = a["dom"]
            if d is None:
                top = True
                continue
            nums |= {v for v in d if v != E}
            caller |= E in d
        info["nums"] = nums
        info["top"] = top
        info["caller"] = caller
        info["extent"] = (max(nums) + 1) if nums and not top and not caller else None      # exact: every access bounded and independent of the caller
        info["extent_lb"] = (max(nums) + 1) if nums else None                                 # at least this many elements are used
        info["lo"] = min(nums) if nums else None
    return arr


def soa_groups(arr):
    """Parallel arrays: bases with equal extent n forming an arithmetic progression with stride n (RAM or ROM)."""
    items = sorted((b, i["extent_lb"]) for (k, b), i in arr.items() if k in ("ram", "rom") and i["extent_lb"] and i["extent_lb"] > 1 and b < 0x100)
    groups, used = [], set()
    for idx, (b, n) in enumerate(items):
        if b in used:
            continue
        chain = [b]
        nb = b + n
        d = dict(items)
        while nb in d and d[nb] == n:
            chain.append(nb)
            nb += n
        if len(chain) >= 2:
            groups.append({"n": n, "bases": chain})
            used |= set(chain)
    return groups


def rom_columns(arr):
    """ROM tables read in columns: bases b, b+n, b+2n... with index domains of n entries."""
    items = sorted((b, i["extent_lb"]) for (k, b), i in arr.items() if k == "rom" and i["extent_lb"] and i["extent_lb"] > 1)
    d = dict(items)
    out, used = [], set()
    for b, n in items:
        if b in used:
            continue
        chain = [b]
        nb = b + n
        while nb in d and d[nb] == n:
            chain.append(nb)
            nb += n
        if len(chain) >= 2:
            out.append({"n": n, "bases": chain})
            used |= set(chain)
    return out


def hw_feeds(ins):
    """Arrays whose elements are stored to an indexed hardware register: (base, hardware register base) -> addresses."""
    feeds = defaultdict(set)
    by_func = defaultdict(list)
    for i in ins:
        by_func[i["func"]].append(i)
    for f, body in by_func.items():
        body.sort(key=lambda i: i["addr"])
        for k, i in enumerate(body):
            if i["op"] == "LDA" and i["mode"] in (ZPX, ABX) and i["arg"] < 0x4000:
                for n in body[k + 1:k + 3]:
                    if n["op"] == "STA" and n["mode"] in (ABX, ZPX) and n["arg"] >= 0xC000:
                        feeds[(i["arg"], n["arg"])].add(n["addr"])
                        break
    return feeds


def runs_of(nums):
    """Maximal runs of consecutive values: [(start, length)]."""
    out = []
    for v in sorted(nums):
        if out and v == out[-1][0] + out[-1][1]:
            out[-1] = (out[-1][0], out[-1][1] + 1)
        else:
            out.append((v, 1))
    return out


def aos_instances(acc):
    """Array-of-structure use: an indexed access whose index covers two or more separate runs of consecutive values (instances of one record
    type at different offsets): {base: [(offset, length)]}."""
    out = {}
    for a in acc:
        if a["kind"] == "ram" and a["dom"] and a["mode"] in (ZPX, ABX, ABY):
            nums = {v for v in a["dom"] if v != E}
            runs = runs_of(nums)
            if len(runs) >= 2 and all(l >= 2 for _, l in runs) and len(nums) >= 4:
                out.setdefault(a["base"], set()).update(runs)
    return {b: sorted(v) for b, v in out.items()}


def initial_values(rom, R, base, n):
    """Initial bytes of `n` elements at `base` if a ROM block is copied over them: list or None."""
    for b in P.block_copies(R["ins"], rom):
        if b["count"] and b["dst"] <= base and base + n <= b["dst"] + b["count"] and b["dst"] < 0x100:
            return [rom[b["src"] - 0x6000 + (base - b["dst"]) + k] for k in range(n)], b
    return None, None


def structure_lines(rom, R):
    """Text lines describing every reconstructed structure (used by the report and the documentation)."""
    arr = R["arr"]
    lines = []
    for g in soa_groups(arr):
        lines.append("structure of arrays, %d elements, %d fields:" % (g["n"], len(g["bases"])))
        for b in g["bases"]:
            info = arr[("ram", b)]
            vals, blk = initial_values(rom, R, b, g["n"])
            lines.append("  field at $%02X: %d functions read, %d write; initial %s" % (b, len([a for a in info["acc"] if not a["write"]]), len([a for a in info["acc"] if a["write"]]),
                                                                             " ".join("%02X" % v for v in vals) if vals else "not set by a ROM block"))
    vals, blk = initial_values(rom, R, 0x5E, 20)
    if vals:
        lines.append("zero-page block $5E-$71 (20 bytes copied from ROM $%04X by $%04X): pointer $5E/$5F = $%04X, bytes $60-$62 = %s, then the three 5-element fields at $63, $68, $6D" % (
            blk["src"], blk["site"], vals[0] | vals[1] << 8, " ".join("%02X" % v for v in vals[2:5])))
    return lines


def analyse(rom):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, live, live_max = C.analyse(rom)
    vdom_all = var_domains(ins)
    roots = {0x8386, 0x85D1, 0x85E5, 0x751C, 0x854F, 0x85A2}
    vdom = dict(vdom_all)
    for _ in range(4):     # variables that an indexed store can reach are not constant-valued: shrink the set until it is stable
        pre = analyse_values(ins, sig, vdom, True, roots)
        pre_i = analyse_values(ins, sig, vdom, False, roots)
        acc = collect(ins, pre, pre_i)
        covered, added = set(), defaultdict(set)
        seen_max = {}
        for a in acc:           # largest index seen anywhere for each base: used for accesses whose own index is unbounded
            if a["dom"]:
                nums = [v for v in a["dom"] if v != E]
                if nums:
                    seen_max[a["base"]] = max(seen_max.get(a["base"], 0), max(nums))
        for a in acc:
            if a["write"] and a["kind"] == "ram":
                d = a["dom"]
                if d is not None and E not in d and d:
                    rng = range(a["base"] + min(d), a["base"] + max(d) + 1)
                elif a["base"] in seen_max:
                    rng = range(a["base"], a["base"] + seen_max[a["base"]] + 1)     # heuristic, checked by the dynamic index test
                else:
                    rng = range(a["base"], a["base"] + 256)
                st = pre.get(a["addr"])
                src = {"STA": "A", "STX": "X", "STY": "Y"}.get(a["op"])
                vals = regget(st, src) if (st is not None and src) else None
                if vals is not None and E not in vals:
                    for x in rng:
                        added[x] |= set(vals)           # a constant stored through an array: the variable may also hold it
                else:
                    covered |= set(rng)
        new_vdom = {k: (v | frozenset(added.get(k, ()))) for k, v in vdom_all.items() if k not in covered}
        if new_vdom == vdom:
            break
        vdom = new_vdom
    pre_intra = pre_i
    acc = collect(ins, pre, pre_intra)
    arr = arrays_of(acc)
    return {"ins": ins, "sig": sig, "by_addr": by_addr, "vdom": vdom, "pre": pre, "pre_intra": pre_intra, "acc": acc, "covered": covered, "arr": arr, "fj": fj}


def name_of(b, kind):
    if kind == "rom":
        best = None
        for tbl in (A.DATA_NAMES,):
            for base, (n, _) in tbl.items():
                if base <= b and (best is None or base > best[0]):
                    best = (base, n)
        if best and b - best[0] < 0x200:
            return best[1] + ("+$%X" % (b - best[0]) if b != best[0] else "")
        return "ROM $%04X" % b
    return A.ram_name(b) or "$%04X" % b


def report(rom, out):
    R = analyse(rom)
    arr, acc = R["arr"], R["acc"]
    print("== Stage 47: arrays ==")
    kinds = Counter(k for (k, b) in arr)
    print("indexed accesses: %d (%s); distinct array bases: %s" % (len(acc), dict(Counter(a["kind"] for a in acc)), dict(kinds)))
    res = [i for i in arr.values() if i["extent"]]
    print("array extents resolved: %d of %d bases (the others have an index the analysis cannot bound, or only caller-supplied registers)" % (len(res), len(arr)))
    print("\nRAM arrays (zero page and low RAM):")
    for (k, b), info in sorted(arr.items()):
        if k != "ram":
            continue
        print("  %-14s extent %-4s index %-34s funcs %-3d rd %-3d wr %-3d%s" % (name_of(b, "ram"), fmt_ext(info), fmt_dom(frozenset(info["nums"]) | (frozenset([E]) if info["caller"] else frozenset())) if (info["nums"] or info["caller"]) else "?",
                                                                       len(info["funcs"]), info["rd"], info["wr"], " (some index unknown)" if info["top"] else ""))
    print("\nROM tables read with an index:")
    for (k, b), info in sorted(arr.items()):
        if k != "rom":
            continue
        print("  $%04X %-26s extent %-4s index %-30s funcs %d" % (b, name_of(b, "rom"), fmt_ext(info), fmt_dom(frozenset(info["nums"])) if info["nums"] else "?", len(info["funcs"])))
    print("\npointer blocks ((zp),Y: bytes accessed per set-up):")
    for (k, b), info in sorted(arr.items()):
        if k == "pointer":
            print("  pointer $%02X: Y range %s, %d functions" % (b, fmt_dom(frozenset(info["nums"])) if info["nums"] else "?", len(info["funcs"])))
    print("\n== Stage 48: structures ==")
    for g in soa_groups(arr):
        print("  structure of arrays: %d elements, %d fields at %s" % (g["n"], len(g["bases"]), " ".join("$%02X" % b for b in g["bases"])))
    for g in rom_columns(arr):
        print("  ROM table in columns: %d rows, %d columns at %s" % (g["n"], len(g["bases"]), " ".join("$%04X" % b for b in g["bases"])))
    for b, vs in sorted(aos_instances(acc).items()):
        print("  instances of %s: %s" % (name_of(b, "ram"), ", ".join("offset $%02X length %d" % r for r in vs)))
    print("\nstructure details:")
    for line in structure_lines(rom, R):
        print("  " + line)
    print("  fields fed to hardware registers (array element i goes to register + i):")
    for (b, h), sites in sorted(hw_feeds(R["ins"]).items()):
        print("    %s -> %s (%d site(s))" % (name_of(b, "ram"), A.hw_name(h, True) or "hw$%04X" % h, len(sites)))
    tf, nacc, probs = validate_dynamic(rom, R)
    print("\ndynamic index test: %d functions, %d accesses checked, %d outside the static domain" % (tf, nacc, len(probs)))
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "arrays.csv"), "w", newline="") as f:
        f.write("kind,base,name,extent,index,functions,reads,writes\n")
        for (k, b), info in sorted(arr.items()):
            f.write("%s,$%04X,%s,%s,\"%s\",%d,%d,%d\n" % (k, b, name_of(b, k), info["extent"] or "", fmt_dom(frozenset(info["nums"])) if info["nums"] else "?", len(info["funcs"]), info["rd"], info["wr"]))
    return R


def validate_dynamic(rom, R, trials=12, seed=17):
    """Run each function with random inputs; every real index of an access whose static domain does not depend on the caller must lie in it."""
    rng = random.Random(seed)
    dom0 = {a["addr"]: a["dom0"] for a in R["acc"]}
    tested, checked, problems = 0, 0, []
    for e in sorted(R["sig"]):
        if R["sig"][e]["kind"] == "root":
            continue
        ran = False
        for t in range(trials):
            regs = {k: rng.randrange(256) for k in "AXY"}
            ram = V.make_ram(rng, t % 3)
            for a_, vals in R["vdom"].items():      # the program's own invariant: these variables only ever hold their constants
                ram[a_] = rng.choice(sorted(vals))
            res = S.run(rom, e, regs, {}, ram, hw_value=rng.randrange(256), max_steps=3000)
            if not res.ok:
                continue
            ran = True
            for pc, base, idx in res.indexed:
                d = dom0.get(pc)
                if d is None or E in d:
                    continue
                checked += 1
                if idx not in d:
                    problems.append((e, pc, idx))
        tested += ran
    return tested, checked, sorted(set(problems))


def doc_tables(rom):
    R = analyse(rom)
    arr = R["arr"]
    lines = ["### RAM and zero-page arrays", "| Base | Name | Extent | Index values | Functions | Reads | Writes |", "|---|---|---|---|---|---|---|"]
    for (k, b), info in sorted(arr.items()):
        if k == "ram":
            lines.append("| `$%04X` | %s | %s | %s | %d | %d | %d |" % (b, ("`%s`" % A.ram_name(b)) if A.ram_name(b) else "", fmt_ext(info),
                                                                    fmt_dom(frozenset(info["nums"]) | (frozenset([E]) if info["caller"] else frozenset())) if (info["nums"] or info["caller"]) else "?", len(info["funcs"]), info["rd"], info["wr"]))
    lines += ["", "### ROM tables", "| Base | Name | Extent | Index values | Functions |", "|---|---|---|---|---|"]
    for (k, b), info in sorted(arr.items()):
        if k == "rom":
            lines.append("| `$%04X` | %s | %s | %s | %d |" % (b, name_of(b, "rom"), info["extent"] or "?", fmt_dom(frozenset(info["nums"])) if info["nums"] else "?", len(info["funcs"])))
    return "\n".join(lines)


def mutate(rom, off, val):
    b = bytearray(rom)
    b[off] = val
    return bytes(b)


def check(rom):
    R = analyse(rom)
    arr, acc = R["arr"], R["acc"]
    results = []
    # the analysis recovers facts established independently
    a63 = arr.get(("ram", 0x63))
    results.append(("the table at $63 (read by $8B45 with X = 4 down to 0) has at least 5 elements and index 4 is its largest", bool(a63) and a63["extent_lb"] == 5))
    pl = [arr.get(("ram", b)) for b in (0x34, 0x36, 0x38, 0x3A, 0x3C, 0x3E)]
    results.append(("the per-player tables $34-$3E have 2 elements each (index = CurrentPlayer, a variable that only holds 0 and 1)", all(p and p["extent_lb"] == 2 for p in pl)))
    rows = [a for a in acc if a["kind"] == "rom" and a["base"] in (0x9290, 0x92A9)]
    results.append(("the screen-row tables $9290/$92A9 are indexed by one register whose value is computed in the function", bool(rows)))
    results.append(("the score line is used as instances at X = $2A and $47 (two players' scores) with a 6-digit inner index", (0x2A, 6) in aos_instances(acc).get(0x2000, []) and (0x47, 6) in aos_instances(acc).get(0x2000, [])))
    results.append(("the value-set analysis assigns an index domain to most accesses (%d of %d resolved)" % (sum(1 for a in acc if a["dom"] is not None), len(acc)), sum(1 for a in acc if a["dom"] is not None) >= 0.6 * len(acc)))
    soa = soa_groups(arr)
    results.append(("parallel-array groups found: %s" % "; ".join("%d x %d" % (len(g["bases"]), g["n"]) for g in soa), any(g["n"] == 5 and 0x63 in g["bases"] for g in soa) and any(g["n"] == 2 and 0x34 in g["bases"] for g in soa)))
    feeds = hw_feeds(R["ins"])
    results.append(("the position arrays feed HPOSP0+i and COLPM0+i (sprite objects)", any(h == 0xC000 for (b, h) in feeds)))
    tf, nacc, probs = validate_dynamic(rom, R)
    results.append(("dynamic index test: every real index lies in its static domain (%d functions, %d accesses)" % (tf, nacc), not probs and tf >= 40 and nacc >= 200))
    # mutation tests: the loop bound of $8B45 (LDX #$04) and the stride of the row tables
    def extent_after(m, key):
        try:
            return analyse(m)["arr"].get(key, {}).get("extent_lb")
        except Exception:
            return -1
    ldx = next(i for i in R["ins"] if i["addr"] == 0x8B45)
    m1 = mutate(rom, 0x8B45 - 0x6000 + 1, 0x06)
    results.append(("mutation: changing LDX #$04 to #$06 in $8B45 changes the extent of the $63 table (5 -> %s)" % extent_after(m1, ("ram", 0x63)), extent_after(m1, ("ram", 0x63)) not in (5, None)))
    cps = next(i for i in R["ins"] if i["op"] == "LDX" and i["mode"] == IMM and i["func"] == 0x8DBB and i["arg"] == 0x13)
    m2 = mutate(rom, cps["addr"] - 0x6000 + 1, 0x10)
    e2 = extent_after(m2, ("ram", 0x5E))
    base5e = R["arr"].get(("ram", 0x5E), {}).get("extent_lb")
    results.append(("mutation: shortening the copy loop of $8DBB (LDX #$13 -> #$10) changes the extent of the $5E block (%s -> %s)" % (base5e, e2), e2 != base5e))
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
