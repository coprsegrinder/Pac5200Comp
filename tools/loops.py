#!/usr/bin/env python3
"""Stage 34: loop identification.

Per function (tools/functions.py): natural loops from back edges (the head dominates the tail), merged by head; nesting by body
containment; classification by what the body does:
  counted        an index register (X or Y) is stepped once per iteration and tested (DEX/DEY + BPL/BNE, or INX/INY + compare);
                 the iteration count is given when a `LDX/LDY #n` initialisation precedes the loop
  wait           polling loop: loads/compares and branches only; the polled location is named (flag, hardware register)
  copy/fill      counted loop that stores through an indexed or pointer address
  with calls     loop body contains JSR (a processing loop)
  general        anything else (retry or state loops)
Irreducible retreating edges (loops with a second entry) are listed separately.

Output (local, derived): analysis/db/loops.csv.   Usage: python -I tools/loops.py [rom] [--out analysis/db]    Exit code 0.
"""
import os
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import functions as F  # noqa: E402
import trace_opcodes as T  # noqa: E402

STORES = {"STA", "STX", "STY"}
LOADS = {"LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "BIT", "AND", "ORA", "EOR"}


def analyse_function(entry, body, succ, preds_all):
    """Dominators, natural loops (dict head -> tails/body), irreducible edges, dominator sets and predecessors of one function body."""
    body = set(body)
    order, seen, stack, retreating = [], {entry}, [(entry, iter(succ[entry]))], []
    onstack = {entry}
    while stack:
        node, it = stack[-1]
        nxt = next((d for d in it if d in body), None)
        if nxt is None:
            order.append(node)
            onstack.discard(node)
            stack.pop()
            continue
        if nxt in onstack:
            retreating.append((node, nxt))
        elif nxt not in seen:
            seen.add(nxt)
            onstack.add(nxt)
            stack.append((nxt, iter(succ[nxt])))
    rpo = list(reversed(order))
    pred = defaultdict(list)
    for s in rpo:
        for d in succ[s]:
            if d in body:
                pred[d].append(s)
    dom = {n: set(rpo) for n in rpo}
    dom[entry] = {entry}
    changed = True
    while changed:
        changed = False
        for n in rpo:
            if n == entry:
                continue
            ps = [dom[p] for p in pred[n] if p in dom]
            nd = {n} | (set.intersection(*ps) if ps else set())
            if nd != dom[n]:
                dom[n] = nd
                changed = True
    loops = defaultdict(lambda: {"tails": [], "body": set()})
    irreducible = []
    for tail, head in retreating:
        if head in dom.get(tail, ()):
            lp = loops[head]
            lp["tails"].append(tail)
            lb, work = {head}, []
            if tail != head:
                lb.add(tail)
                work = [tail]
            while work:
                x = work.pop()
                for p in pred[x]:
                    if p not in lb:
                        lb.add(p)
                        work.append(p)
            lp["body"] |= lb
        else:
            irreducible.append((tail, head))
    return loops, irreducible, dom, pred


def verify_loop(head, lp, dom, pred, succ):
    """Properties of a natural loop; returns a list of problems."""
    problems = []
    body = lp["body"]
    if head not in body:
        problems.append("head not in body")
    for n in body:
        if head not in dom.get(n, ()):
            problems.append("block $%04X is not dominated by the head" % n)
        if n != head:
            for p in pred[n]:
                if p not in body:
                    problems.append("block $%04X is entered from outside the loop ($%04X)" % (n, p))
    for tl in lp["tails"]:
        if head not in succ[tl]:
            problems.append("tail $%04X has no edge to the head" % tl)
    return problems


def classify(head, lp, bmap, ins_by_block, entry_succ, exits_of):
    insns = [i for b in sorted(lp["body"]) for i in ins_by_block[b]]
    ops = Counter(i["op"] for i in insns)
    calls = ops["JSR"]
    stepped = {r: ops["DE" + r] + ops["IN" + r] for r in ("X", "Y")}
    reg = next((r for r in ("X", "Y") if stepped[r] == 1), None)
    # the exit test: a conditional branch at the end of a loop block with one successor outside the loop
    exit_branch = None
    for b in sorted(lp["body"]):
        last = ins_by_block[b][-1]
        if last["kind"] == "cond" and (last["target"] not in lp["body"] or (last["addr"] + last["len"]) not in lp["body"]):
            exit_branch = (b, last, ins_by_block[b][-2] if len(ins_by_block[b]) > 1 else None)
            break
    stores = [i for i in insns if i["op"] in STORES]
    detail = ""
    kind = "general"
    if reg and exit_branch and exit_branch[2] is not None and exit_branch[2]["op"] in ("DE" + reg, "IN" + reg, "CP" + reg, "CMP"):
        kind = "counted"
        detail = "register %s" % reg
        # initialisation: LDreg #n before the head (search the instructions that precede the head in address order)
        pre = [i for bb in sorted(bmap) if bb < head for i in ins_by_block[bb]][-6:]
        for i in reversed(pre):
            if i["op"] == "LD" + reg and i["mode"] == T.IMM:
                n = i["arg"]
                if exit_branch[2]["op"] == "DE" + reg:
                    detail += ", from #$%02X: %d iterations" % (n, n + 1 if exit_branch[1]["op"] == "BPL" else n)
                break
        indexed_store = any(i["mode"] in (T.ABX, T.ABY, T.IZX, T.IZY, T.ZPX, T.ZPY) for i in stores)
        if indexed_store and len(insns) <= 16 and not calls:
            kind = "copy/fill"
        elif calls:
            kind = "counted, with calls"
        elif len(insns) > 16:
            kind = "counted, large body"
    elif not stores and not calls and not any(i["op"] in ("INC", "DEC", "ASL", "LSR", "ROL", "ROR", "PHA", "PLA", "ADC", "SBC") for i in insns) \
            and not any(i["op"] in ("INX", "INY", "DEX", "DEY") for i in insns):
        loads = [i for i in insns if i["op"] in LOADS and i["mode"] in (T.ZP, T.ABS)]
        if loads:
            kind = "wait"
            a = loads[0]["arg"]
            detail = "polls %s" % (A.hw_name(a, False) if a >= 0xC000 and A.hw_name(a, False) else A.ram_name(a) or "$%04X" % a)
    elif calls:
        kind = "with calls"
        detail = "%d call(s)" % calls
    wsync = any(i["op"] in STORES and i["mode"] == T.ABS and i["arg"] == 0xD40A for i in insns)
    hw_poll = any(i["op"] in LOADS and i["mode"] in (T.ABS, T.ABX, T.ABY) and i["arg"] >= 0xC000 and i["arg"] < 0xF800 for i in insns)
    if wsync:
        detail += ("; " if detail else "") + "uses WSYNC (scan-line timing)"
    elif hw_poll and kind != "wait":
        detail += ("; " if detail else "") + "reads hardware"
    return kind, detail, len(insns), sum(i["len"] for i in insns)


def main(argv):
    path, out = "Pac-Man.a52", os.path.join("analysis", "db")
    i = 0
    while i < len(argv):
        if argv[i] == "--out":
            out = argv[i + 1]
            i += 1
        else:
            path = argv[i]
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    fj, cfg, ins = F.build(rom)
    blocks = {b["start"]: b for b in cfg["blocks"]}
    ins_by_block = {b["start"]: [x for x in ins if b["start"] <= x["addr"] < b["next"]] for b in cfg["blocks"]}
    succ = defaultdict(list)
    for e in cfg["edges"]:
        succ[e["from"]].append(e["to"])
    rows, irreducible_all, problems = [], [], []
    for f in fj["functions"]:
        loops, irr, dom, pred = analyse_function(f["entry"], f["block_starts"], succ, None)
        for head, lp in loops.items():
            problems += ["function $%04X loop $%04X: %s" % (f["entry"], head, x) for x in verify_loop(head, lp, dom, pred, succ)]
        irreducible_all += [(f["entry"], t, h) for t, h in irr]
        items = sorted(loops.items(), key=lambda kv: (len(kv[1]["body"]), kv[0]))
        for head, lp in items:
            kind, detail, ni, nb = classify(head, lp, blocks, ins_by_block, None, None)
            depth = 1 + sum(1 for h2, l2 in loops.items() if h2 != head and lp["body"] < l2["body"])
            rows.append({"function": f["entry"], "head": head, "tails": sorted(lp["tails"]), "blocks": len(lp["body"]), "instructions": ni, "bytes": nb,
                         "depth": depth, "kind": kind, "detail": detail,
                         "inner": sum(1 for h2, l2 in loops.items() if h2 != head and l2["body"] < lp["body"])})
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "loops.csv"), "w", newline="") as fh:
        fh.write("function,head,tails,blocks,instructions,bytes,depth,kind,detail\n")
        for r in sorted(rows, key=lambda r: (r["function"], r["head"])):
            fh.write("$%04X,$%04X,%s,%d,%d,%d,%d,%s,\"%s\"\n" % (r["function"], r["head"], " ".join("$%04X" % t for t in r["tails"]), r["blocks"], r["instructions"], r["bytes"], r["depth"], r["kind"], r["detail"]))
    print("loops: %d (natural loops merged by head) in %d of %d functions; %d irreducible retreating edges" % (
        len(rows), len({r["function"] for r in rows}), len(fj["functions"]), len(irreducible_all)))
    kinds = Counter(r["kind"] for r in rows)
    print("by kind:", dict(kinds.most_common()))
    print("nesting depth: %s; deepest %d; loops that contain other loops: %d" % (dict(sorted(Counter(r["depth"] for r in rows).items())), max(r["depth"] for r in rows), sum(1 for r in rows if r["inner"])))
    cnt = [r for r in rows if r["kind"] in ("counted", "copy/fill") and "iterations" in r["detail"]]
    print("counted loops with a known iteration count: %d of %d" % (len(cnt), sum(1 for r in rows if r["kind"] in ("counted", "copy/fill"))))
    print("iteration counts seen:", dict(sorted(Counter(int(r["detail"].split(": ")[1].split()[0]) for r in cnt).items())))
    print("\nwait (polling) loops:")
    for r in rows:
        if r["kind"] == "wait":
            print("  head $%04X in function $%04X: %s" % (r["head"], r["function"], r["detail"]))
    print("\nloops that use WSYNC or read hardware:")
    for r in rows:
        if "WSYNC" in r["detail"] or "reads hardware" in r["detail"]:
            print("  head $%04X (function $%04X): %s, %d instructions; %s" % (r["head"], r["function"], r["kind"], r["instructions"], r["detail"]))
    print("\nlargest loops (instructions, kind, head, function):")
    for r in sorted(rows, key=lambda r: -r["instructions"])[:8]:
        print("  %4d  %-10s head $%04X in $%04X  depth %d, %d inner loops" % (r["instructions"], r["kind"], r["head"], r["function"], r["depth"], r["inner"]))
    print("\nloop property check (head dominates the body, single entry at the head, tails return to the head): %s" % ("all %d loops pass" % len(rows) if not problems else "FAILED: %s" % problems[:3]))
    print("irreducible retreating edges (function, from -> to):", ["$%04X: $%04X -> $%04X" % x for x in irreducible_all])
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
