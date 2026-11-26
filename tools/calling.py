#!/usr/bin/env python3
"""Stages 36-38: function calls, parameters and return values.

Stage 36  call graph at function level (callers, callees, depth, recursion, execution contexts)
Stage 37  parameters: registers, flags and memory locations a function needs (liveness at its entry over the whole program)
Stage 38  return values: registers and flags a function changes that its callers use afterwards; preserved registers

Method: instruction-level liveness over the whole program (a call edge into the callee, return edges from each RTS to the
continuation of every caller, including callers of functions that tail-call into it), using the effects of tools/effects.py.
Context-insensitive: a function's needs are the union over all its call sites (sound, may over-approximate).
`params` = needed given what the callers actually use afterwards; `params_max` = needed if every register and flag were observed
at return (the superset used for the dynamic soundness test).

Usage: python -I tools/calling.py [rom] [--out analysis/db]         analyse and report (writes calling.csv)
       python -I tools/calling.py [rom] --validate                  dynamic soundness test with the 6502 simulator (tools/sim6502.py)
       python -I tools/calling.py [rom] --show 86CC                 print the signature of one function
Exit code 0 = ok (validate: 0 only if no unsoundness found).
"""
import os
import random
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import effects as E  # noqa: E402
import functions as F  # noqa: E402
import sim6502 as S  # noqa: E402
import trace_opcodes as T  # noqa: E402

BASE = 0x6000
RF = set(E.REGS) | set(E.FLAGS)


def tok_name(t, write=False):
    """Readable name of a memory token (hardware tokens use the write-side register name when write=True)."""
    kind, v = t.split(":")
    a = int(v, 16)
    if kind == "z":
        return A.ram_name(a) or "$%04X" % a
    if kind == "a":
        return "array@" + (A.ram_name(a) or "$%04X" % a)
    if kind == "p":
        return "via pointer " + (A.ram_name(a) or "$%02X" % a)
    if kind == "h":
        return A.hw_name(a, write) or A.hw_name(a, not write) or "hw$%04X" % a
    return t


def build(rom):
    fj, cfg, ins = F.build(rom)
    by_addr = {i["addr"]: i for i in ins}
    fe = {f["entry"]: f for f in fj["functions"]}
    block_func = {}
    for f in fj["functions"]:
        for b in f["block_starts"]:
            block_func[b] = f["entry"]
    blocks = sorted(b["start"] for b in cfg["blocks"])
    import bisect

    def func_of(addr):
        k = bisect.bisect_right(blocks, addr) - 1
        return block_func[blocks[k]]

    for i in ins:
        u, m, y = E.effects(i["op"], i["mode"], i["arg"])
        i["uses"], i["must"], i["may"] = u, m, y
        i["func"] = func_of(i["addr"])
    # call and tail-call structure
    call_sites = defaultdict(list)  # callee function entry -> [jsr addresses]
    for i in ins:
        if i["kind"] == "jsr":
            call_sites[i["target"]].append(i["addr"])
    tail_to = defaultdict(set)  # function g -> functions that jump (tail-call) into g
    for src, dst in fj["tail_calls"]:
        tail_to[dst].add(src)
    return fj, cfg, ins, by_addr, fe, call_sites, tail_to


def up_closure(g, tail_to):
    """g and every function from which g is reached through tail calls."""
    seen, work = set(), [g]
    while work:
        x = work.pop()
        if x in seen:
            continue
        seen.add(x)
        work += list(tail_to.get(x, ()))
    return seen


def liveness(ins, by_addr, call_sites, tail_to, exit_all):
    """Instruction-level liveness; returns live_in dict (address -> set of tokens). exit_all: every register/flag live at RTS."""
    succ = {}
    entry_set = {i["func"] for i in ins}
    conts = {}
    for g in entry_set:
        conts[g] = [a + 3 for h in up_closure(g, tail_to) for a in call_sites.get(h, [])]
    order = [i["addr"] for i in ins]
    for i in ins:
        a, k, nxt = i["addr"], i["kind"], i["addr"] + i["len"]
        if k == "cond":
            succ[a] = [i["target"], nxt]
        elif k == "jmp":
            succ[a] = [i["target"]]
        elif k == "jsr":
            succ[a] = [i["target"]]
        elif k == "rts":
            succ[a] = [c for c in conts[i["func"]] if c in by_addr]
        elif k == "rti":
            succ[a] = []
        else:
            succ[a] = [nxt]
    live = {a: set() for a in order}
    changed = True
    rts_addrs = {i["addr"] for i in ins if i["kind"] == "rts"}
    while changed:
        changed = False
        for a in reversed(order):
            i = by_addr[a]
            out = set()
            for s in succ[a]:
                out |= live[s]
            if exit_all and a in rts_addrs:
                out |= RF
            new = i["uses"] | (out - i["must"])
            if new != live[a]:
                live[a] = new
                changed = True
    return live, succ


def must_defs(fj, ins, by_addr, fe):
    """Forward must-analysis: tokens defined on every path from a function's entry to its returns (callee summaries included)."""
    universe = set(RF)
    for i in ins:
        universe |= i["must"]
    mustdef = {e: set(universe) for e in fe}
    funcs = {e: sorted([i for i in ins if i["func"] == e], key=lambda i: i["addr"]) for e in fe}
    changed = True
    while changed:
        changed = False
        for e, body in funcs.items():
            addrs = {i["addr"] for i in body}
            pred = defaultdict(list)
            for i in body:
                a, k, nxt = i["addr"], i["kind"], i["addr"] + i["len"]
                outs = []
                if k == "cond":
                    outs = [i["target"], nxt]
                elif k == "jmp":
                    outs = [i["target"]]
                elif k in ("seq", "jsr"):
                    outs = [nxt]
                for s in outs:
                    if s in addrs:
                        pred[s].append(a)
            out_def = {i["addr"]: set(universe) for i in body}
            for _ in range(len(body) + 2):
                moved = False
                for i in body:
                    a = i["addr"]
                    ind = set() if a == e else (set.intersection(*[out_def[p] for p in pred[a]]) if pred[a] else set(universe) if a != e else set())
                    nd = ind | i["must"]
                    if i["kind"] == "jsr" and i["target"] in mustdef:
                        nd |= mustdef[i["target"]]
                    if nd != out_def[a]:
                        out_def[a] = nd
                        moved = True
                if not moved:
                    break
            contrib = []
            for i in body:
                a, k = i["addr"], i["kind"]
                if k == "rts":
                    contrib.append(out_def[a])
                targets = []
                if k == "cond":
                    targets = [i["target"], a + i["len"]]
                elif k == "jmp":
                    targets = [i["target"]]
                elif k in ("seq", "jsr"):
                    targets = [a + i["len"]]
                for tg in targets:
                    if tg not in addrs and tg in mustdef:
                        contrib.append(out_def[a] | mustdef[tg])
            new = set.intersection(*contrib) if contrib else set()
            if new != mustdef[e]:
                mustdef[e] = new
                changed = True
    return mustdef


def summary_params(ins, by_addr, fe, mustdef, exit_live):
    """Per-function liveness at the entry with exit_live[f] observed at every RTS; calls use callee summaries."""
    params = {e: set() for e in fe}
    funcs = {e: sorted([i for i in ins if i["func"] == e], key=lambda i: i["addr"]) for e in fe}
    changed = True
    while changed:
        changed = False
        for e, body in funcs.items():
            addrs = {i["addr"] for i in body}
            live = {i["addr"]: set() for i in body}
            for _ in range(len(body) + 2):
                moved = False
                for i in reversed(body):
                    a, k, nxt = i["addr"], i["kind"], i["addr"] + i["len"]
                    out = set()
                    if k == "rts":
                        out = set(exit_live[e])
                    elif k == "cond":
                        for s in (i["target"], nxt):
                            out |= live[s] if s in live else params.get(s, set())
                    elif k == "jmp":
                        s = i["target"]
                        out |= live[s] if s in live else params.get(s, set())
                    elif k in ("seq", "jsr"):
                        out |= live[nxt] if nxt in live else params.get(nxt, set())
                    if k == "jsr" and i["target"] in params:
                        new = (out - mustdef[i["target"]]) | params[i["target"]]
                    else:
                        new = i["uses"] | (out - i["must"])
                    if new != live[a]:
                        live[a] = new
                        moved = True
                if not moved:
                    break
            if live[e] != params[e]:
                params[e] = live[e]
                changed = True
    return params


def analyse(rom):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to = build(rom)
    live_needed, succ = liveness(ins, by_addr, call_sites, tail_to, False)
    live_max, _ = liveness(ins, by_addr, call_sites, tail_to, True)
    # transitive may-defs / reads / writes per function
    body_defs, body_uses, callees, tails = {}, {}, {}, defaultdict(set)
    for f in fj["functions"]:
        e = f["entry"]
        insn = [i for i in ins if i["func"] == e]
        body_defs[e] = set().union(*[i["must"] | i["may"] for i in insn])
        body_uses[e] = set().union(*[i["uses"] for i in insn])
        callees[e] = {i["target"] for i in insn if i["kind"] == "jsr"}
    for src, dst in fj["tail_calls"]:
        tails[src].add(dst)
    may_def, reads = {e: set(body_defs[e]) for e in fe}, {e: set(body_uses[e]) for e in fe}
    changed = True
    while changed:
        changed = False
        for e in fe:
            for g in callees[e] | tails[e]:
                if g in fe:
                    nd, nr = may_def[e] | may_def[g], reads[e] | reads[g]
                    if nd != may_def[e] or nr != reads[e]:
                        may_def[e], reads[e] = nd, nr
                        changed = True
    mustdef = must_defs(fj, ins, by_addr, fe)
    exit_needed_all = {}
    for f in fj["functions"]:
        e = f["entry"]
        en = set()
        for h in up_closure(e, tail_to):
            for a in call_sites.get(h, []):
                if a + 3 in live_needed:
                    en |= live_needed[a + 3]
        exit_needed_all[e] = en
    outputs = {e: (may_def[e] & RF) & exit_needed_all[e] for e in fe}
    params = summary_params(ins, by_addr, fe, mustdef, outputs)
    params_max = summary_params(ins, by_addr, fe, mustdef, {e: set(RF) for e in fe})
    sig = {}
    for f in fj["functions"]:
        e = f["entry"]
        defs_rf = may_def[e] & RF
        sig[e] = {"params": sorted(params[e] & RF), "mem_in": sorted(t for t in params[e] if t not in RF),
                  "params_max": sorted(params_max[e] & RF), "mem_in_max": sorted(t for t in params_max[e] if t not in RF),
                  "outputs": sorted(outputs[e]), "clobbers": sorted(defs_rf - outputs[e]),
                  "preserved": sorted(set(E.REGS) - may_def[e]), "writes": sorted(t for t in may_def[e] if t not in RF),
                  "reads": sorted(t for t in reads[e] if t not in RF), "kind": f["kind"], "bytes": f["bytes"], "callees": sorted(callees[e]),
                  "call_sites": len(call_sites.get(e, [])), "has_hw": any(t.startswith("h:") for t in may_def[e] | reads[e]),
                  "sed": any(i["op"] == "SED" for i in ins if i["func"] == e),
                  "mustdef": sorted(mustdef[e] & RF)}
    return fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, live_needed, live_max


def contexts(fj, fe, tail_to, sig):
    """Functions reachable from the start-up chain and from the keyboard handler's own calls (interrupt context)."""
    tails = defaultdict(set)
    for s, d in fj["tail_calls"]:
        tails[s].add(d)

    def reach(root, skip=()):
        seen, work = set(), [root]
        while work:
            x = work.pop()
            if x in seen or x in skip:
                continue
            seen.add(x)
            work += list(sig[x]["callees"]) + list(tails[x])
        return seen
    main = reach(0x8386)
    kbd = reach(0x85E5, skip={0x8391, 0x8497})
    return main, kbd


def signature_line(s, limit=6):
    """One-line signature for the generated source comments."""
    def mem(l, w=False):
        names = [tok_name(t, w) for t in l]
        return ", ".join(names[:limit]) + (", ... (%d more)" % (len(names) - limit) if len(names) > limit else "")
    parts = ["needs %s" % (",".join(s["params"]) or "no registers")]
    if s["mem_in"]:
        parts.append("reads %s" % mem(s["mem_in"]))
    parts.append("returns %s" % (",".join(s["outputs"]) or "nothing in registers"))
    if s["clobbers"]:
        parts.append("clobbers %s" % ",".join(s["clobbers"]))
    if s["preserved"]:
        parts.append("preserves %s" % ",".join(s["preserved"]))
    if s["writes"]:
        parts.append("writes %s" % mem(s["writes"], True))
    return "; ".join(parts)


def sigtext(e, s):
    regs = lambda l: ",".join(l) or "-"
    mem = lambda l, w=False: ", ".join(tok_name(t, w) for t in l) or "-"
    return "$%04X  params: %-10s mem in: %s | outputs: %-8s clobbers: %-8s preserved: %-6s | writes: %s" % (
        e, regs(s["params"]), mem(s["mem_in"]), regs(s["outputs"]), regs(s["clobbers"]), regs(s["preserved"]), mem(s["writes"], True))


def report(rom, out):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, live_needed, live_max = analyse(rom)
    n = len(fe)
    print("== Stage 36: calls ==")
    pairs = {(i["func"], i["target"]) for i in ins if i["kind"] == "jsr"}
    print("call sites: %d to %d distinct functions; caller/callee pairs: %d" % (sum(1 for i in ins if i["kind"] == "jsr"), len({t for _, t in pairs}), len(pairs)))
    fin = Counter(t for _, t in pairs)
    fout = Counter(f for f, _ in pairs)
    print("fan-in (callers per function): max %d, called from one function only: %d; fan-out (callees per function): max %d, functions that call nothing: %d of %d" % (
        max(fin.values()), sum(1 for e in fin if fin[e] == 1), max(fout.values()), n - len(fout), n))
    print("most-called functions:", ", ".join("$%04X x%d" % (e, c) for e, c in Counter({e: len(call_sites[e]) for e in call_sites}).most_common(8)))
    # recursion: cycles in the call graph (call edges only) and loops that run through tail calls
    def find_cycles(g):
        color, cyc = {}, []

        def dfs(x, path):
            color[x] = 1
            for y in g[x]:
                if color.get(y) == 1:
                    cyc.append(path + [x, y])
                elif y not in color:
                    dfs(y, path + [x])
            color[x] = 2
        for e in list(fe):
            if e not in color:
                dfs(e, [])
        return cyc
    gcall, gtail = defaultdict(set), defaultdict(set)
    for f, t_ in pairs:
        gcall[f].add(t_)
    for s_, d_ in fj["tail_calls"]:
        gtail[s_].add(d_)
    cyc_call = find_cycles(gcall)
    cyc_tail = find_cycles(gtail)
    print("recursion (cycles through JSR calls only): %s" % (["->".join("$%04X" % a for a in c) for c in cyc_call[:3]] or "none"))
    members = sorted({a for c in cyc_tail for a in c})
    print("cycles through tail-call jumps (loops that run across several function entries): %d cycles over %d functions%s" % (
        len(cyc_tail), len(members), (": " + " ".join("$%04X" % a for a in members[:14])) if members else ""))
    main, kbd = contexts(fj, fe, tail_to, sig)
    shared = sorted((main & kbd) - {0x85CB})
    print("execution contexts: main flow (from Start) reaches %d functions; the keyboard interrupt handler's own calls reach %d" % (len(main), len(kbd)))
    print("functions reachable from BOTH the main flow and the keyboard handler (possible re-entrancy while the keyboard IRQ interrupts the main flow): %d" % len(shared))
    print("   ", " ".join("$%04X" % e for e in shared[:30]))
    print("vertical-blank and display-list handlers make no calls (%s)" % ", ".join("$%04X" % e for e in (0x85D1, 0x751C, 0x854F, 0x85A2) if not sig[e]["callees"]))
    print("\n== Stage 37: parameters ==")
    cnt = Counter()
    for e, s in sig.items():
        key = ",".join(r for r in E.REGS if r in s["params"]) or "none"
        cnt[key] += 1
    print("register parameters (A, X, Y that the function needs from its caller): %s" % dict(cnt.most_common()))
    fl = Counter(f for s in sig.values() for f in s["params"] if f in E.FLAGS)
    print("flags consumed from the caller (carry etc.): %s" % dict(fl))
    ptr = [e for e, s in sig.items() if any(t.startswith("p:") or t.startswith("a:") for t in s["mem_in"])]
    print("functions that take data through zero-page pointers or arrays: %d" % len([e for e, s in sig.items() if any(t.startswith("p:") for t in s["mem_in"] + s["reads"])]))
    print("functions with global (zero-page/RAM) inputs: %d of %d; with none at all (pure register functions): %d" % (
        sum(1 for s in sig.values() if any(t.startswith("z:") for t in s["mem_in"])), n,
        sum(1 for s in sig.values() if not s["params"] and not s["mem_in"])))
    zp = Counter(tok_name(t) for s in sig.values() for t in s["mem_in"] if t.startswith("z:"))
    print("most-used global inputs (number of functions needing them):", ", ".join("%s x%d" % kv for kv in zp.most_common(10)))
    print("\n== Stage 38: return values ==")
    outc = Counter(",".join(s["outputs"]) or "none" for s in sig.values())
    print("outputs (registers/flags changed by the function and used by a caller afterwards): %s" % dict(outc.most_common()))
    print("functions that return a result in the carry flag: %d; in Z: %d; in N: %d" % (sum(1 for s in sig.values() if "C" in s["outputs"]), sum(1 for s in sig.values() if "Z" in s["outputs"]), sum(1 for s in sig.values() if "N" in s["outputs"])))
    pres = Counter(",".join(s["preserved"]) or "none" for s in sig.values())
    print("registers preserved (never changed, including by callees): %s" % dict(pres.most_common(6)))
    print("\nsignatures of the decoder helpers and a few well-known functions:")
    for e in (0x8700, 0x8702, 0x8709, 0x8712, 0x86CC, 0x90F2, 0x8709):
        print("  " + sigtext(e, sig[e])[:260])
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "calling.csv"), "w", newline="") as f:
        f.write("function,kind,bytes,call_sites,params,mem_in,outputs,clobbers,preserved,writes,reads\n")
        for e in sorted(sig):
            s = sig[e]
            f.write("$%04X,%s,%d,%d,\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\"\n" % (e, s["kind"], s["bytes"], s["call_sites"], ",".join(s["params"]), "; ".join(tok_name(t) for t in s["mem_in"]),
                                                                           ",".join(s["outputs"]), ",".join(s["clobbers"]), ",".join(s["preserved"]), "; ".join(tok_name(t, True) for t in s["writes"]),
                                                                           "; ".join(tok_name(t) for t in s["reads"])))
    return sig


def covered(addr, mem_tokens):
    """Is a dynamically observed RAM address covered by the static memory tokens?"""
    for t in mem_tokens:
        k, v = t.split(":")
        b = int(v, 16)
        if k == "z" and b == addr:
            return True
        if k == "a" and (b <= addr < b + 256 or (b < 0x100 and addr < 0x100)):
            return True
        if k == "p":
            return True
    return False


def validate(rom, trials=6, seed=7, mutate=None):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, live_needed, live_max = analyse(rom)
    if mutate:
        mutate(sig)
    rng = random.Random(seed)
    eligible = [e for e, s in sig.items() if not s["sed"] and s["kind"] != "root"]
    tested, skipped, problems, deps_total = 0, 0, [], 0
    for e in sorted(eligible):
        s = sig[e]
        static_defs = set(s["outputs"]) | set(s["clobbers"])
        ran_any = False
        dyn = set()
        dyn_defs = set()
        for _ in range(trials):
            regs = {k: rng.randrange(256) for k in "AXY"}
            flags = {k: rng.randrange(2) for k in "CZNV"}
            ram = {a: rng.randrange(256) for a in range(0x400)}
            ram.update({a: rng.randrange(256) for a in range(0x400, 0x3400, 61)})
            hv = rng.randrange(256)
            base = S.run(rom, e, regs, flags, ram, hw_value=hv, max_steps=3000)
            if not base.ok:
                continue
            ran_any = True
            # dynamic definitions: registers/flags/memory changed
            for r in "AXY":
                if base.regs[r] != regs[r]:
                    dyn_defs.add(r)
            for f_ in "CZNV":
                if base.regs[f_] != flags[f_]:
                    dyn_defs.add(f_)
            for a, v in base.writes.items():
                if v != ram.get(a, 0):
                    dyn_defs.add("mem:%04X" % a)

            obs = [k for k in ("A", "X", "Y", "C", "Z", "N", "V") if k in static_defs]

            def outputs(res):
                # observed outputs: registers/flags the function can change (a register it never changes only passes through)
                # and every RAM write
                return (tuple(res.regs[k] for k in obs), tuple(sorted(res.writes.items())))
            ref = outputs(base)
            for r in "AXY":
                r2 = dict(regs); r2[r] ^= 0x5A
                res = S.run(rom, e, r2, flags, ram, hw_value=hv, max_steps=3000)
                if res.ok and outputs(res) != ref:
                    dyn.add(r)
            for f_ in "CZNV":
                f2 = dict(flags); f2[f_] ^= 1
                res = S.run(rom, e, regs, f2, ram, hw_value=hv, max_steps=3000)
                if res.ok and outputs(res) != ref:
                    dyn.add(f_)
            for a in sorted(set(base.reads_first))[:24]:
                r2 = dict(ram); r2[a] = (r2.get(a, 0) ^ 0x5A) & 0xFF
                res = S.run(rom, e, regs, flags, r2, hw_value=hv, max_steps=3000)
                if res.ok and outputs(res) != ref:
                    dyn.add("mem:%04X" % a)
            if base.hw_access:
                res = S.run(rom, e, regs, flags, ram, hw_value=hv ^ 0x5A, max_steps=3000)
                if res.ok and outputs(res) != ref:
                    dyn.add("hw")
        if not ran_any:
            skipped += 1
            continue
        tested += 1
        deps_total += len(dyn)
        # soundness 1: every dynamic dependency is among the static maximal inputs
        for d in dyn:
            if d == "hw":
                if not any(t_.startswith(("h:", "p:")) for t_ in s["reads"]):
                    problems.append("function $%04X: dynamic dependency on a hardware read not in the static reads (nor a pointer read)" % e)
            elif d in RF:
                if d not in s["params_max"]:
                    problems.append("function $%04X: dynamic dependency on %s not in static params_max" % (e, d))
            else:
                a = int(d.split(":")[1], 16)
                if not covered(a, s["mem_in_max"]) and not any(t.startswith("p:") for t in s["reads"]):
                    problems.append("function $%04X: dynamic dependency on RAM $%04X not covered by %s" % (e, a, s["mem_in_max"][:4]))
        # soundness 2: every observed definition is among the static may-defs
        for d in dyn_defs:
            if d in RF or d in E.REGS:
                if d not in (set(s["outputs"]) | set(s["clobbers"])):
                    problems.append("function $%04X: observed change of %s not in static outputs/clobbers" % (e, d))
            else:
                a = int(d.split(":")[1], 16)
                if not covered(a, s["writes"]):
                    problems.append("function $%04X: observed write to RAM $%04X not in static writes" % (e, a))
    print("eligible functions (no decimal mode, not an interrupt/start-up root): %d; tested: %d; skipped (infinite loops or errors in every trial): %d" % (len(eligible), tested, skipped))
    print("dynamic dependencies observed in total: %d (all must be inside the static inputs)" % deps_total)
    for p in problems[:10]:
        print("UNSOUND", p)
    print("RESULT:", "static analysis is sound for all tested functions" if not problems else "UNSOUNDNESS FOUND (%d)" % len(problems))
    return 0 if not problems else 1


def main(argv):
    path, out, do_val, show = "Pac-Man.a52", os.path.join("analysis", "db"), False, None
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--out":
            out = argv[i + 1]; i += 1
        elif a == "--validate":
            do_val = True
        elif a == "--show":
            show = int(argv[i + 1], 16); i += 1
        else:
            path = a
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    if do_val:
        return validate(rom)
    if show is not None:
        sig = analyse(rom)[7]
        print(sigtext(show, sig[show]))
        return 0
    report(rom, out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
