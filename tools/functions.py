#!/usr/bin/env python3
"""Stage 35: function boundaries.

Resolves the overlapping routine bodies of the control-flow graph (tools/build_cfg.py) into FUNCTIONS: every basic block belongs to
exactly one function. Entries are the roots (entry vector, handlers) and every JSR target; a branch or jump into another function's
entry is a TAIL CALL and ends the body; blocks reachable from several functions without being an entry (shared tails) become entries
of their own ("tail functions") until no block is shared.

Output (local, derived): analysis/db/functions.json and functions.csv.
Usage: python -I tools/functions.py [rom] [--out analysis/db]       build, self-check, report
       python -I tools/functions.py [rom] --check [--functions p]    verify a saved partition against a fresh CFG
Exit code 0 = built/verified, 1 = failure.
"""
import json
import os
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import build_cfg as C  # noqa: E402


def partition(cfg):
    blocks = {b["start"]: b for b in cfg["blocks"]}
    succ, pred = defaultdict(list), defaultdict(list)
    for e in cfg["edges"]:
        succ[e["from"]].append(e["to"])
        pred[e["to"]].append(e["from"])
    called = {c["to"] for c in cfg["call_edges"]}
    entries = set(cfg["roots"]) | called
    tails = set()
    while True:
        E = entries | tails
        bodies, tail_calls = {}, []
        for e in E:
            body, work = set(), [e]
            while work:
                x = work.pop()
                if x in body:
                    continue
                if x in E and x != e:
                    tail_calls.append((e, x))
                    continue
                body.add(x)
                work += succ[x]
            bodies[e] = body
        owners = defaultdict(set)
        for e, body in bodies.items():
            for b in body:
                owners[b].add(e)
        shared = {b for b, o in owners.items() if len(o) > 1}
        if not shared:
            break
        heads = {b for b in shared if any(p not in shared for p in pred[b])}
        if not heads:
            heads = {min(shared)}
        tails |= heads
    return {"entries": sorted(entries), "tail_functions": sorted(tails), "bodies": {e: sorted(b) for e, b in bodies.items()},
            "tail_calls": sorted(set(tail_calls))}


def build(rom):
    cfg, ins = C.build(rom)
    p = partition(cfg)
    blocks = {b["start"]: b for b in cfg["blocks"]}
    callers = defaultdict(list)
    for c in cfg["call_edges"]:
        callers[c["to"]].append(c["from"])
    funcs = []
    tailset = set(p["tail_functions"])
    for e in sorted(p["bodies"]):
        body = p["bodies"][e]
        bs = [blocks[b] for b in body]
        ends = Counter(b["ends_with"] for b in bs)
        callees = sorted({c for b in bs for c in b["calls"]})
        kind = "root" if e in cfg["roots"] else "tail function" if e in tailset and e not in {c["to"] for c in cfg["call_edges"]} else "subroutine"
        funcs.append({"entry": e, "kind": kind, "blocks": len(body), "instructions": sum(b["instructions"] for b in bs),
                      "bytes": sum(b["bytes"] for b in bs), "block_starts": body, "returns": ends["rts"] + ends["rti"],
                      "call_sites": len(callers[e]), "callees": callees,
                      "ranges": _ranges(bs),
                      "tail_calls_out": sorted({y for x, y in p["tail_calls"] if x == e})})
    return {"rom_sha256": cfg["rom_sha256"], "roots": cfg["roots"], "functions": funcs, "tail_calls": [list(x) for x in p["tail_calls"]],
            "blocks": len(cfg["blocks"]), "instructions": cfg["instructions"]}, cfg, ins


def _ranges(bs):
    """Contiguous address ranges covered by a set of blocks."""
    out = []
    for b in sorted(bs, key=lambda b: b["start"]):
        if out and out[-1][1] == b["start"]:
            out[-1][1] = b["next"]
        else:
            out.append([b["start"], b["next"]])
    return out


def check(rom, fj):
    fresh, cfg, ins = build(rom)
    errors = []
    if fj["rom_sha256"] != fresh["rom_sha256"]:
        errors.append("partition belongs to a different ROM")
    owner = defaultdict(list)
    for f in fj["functions"]:
        for b in f["block_starts"]:
            owner[b].append(f["entry"])
    allb = {b["start"] for b in cfg["blocks"]}
    miss = allb - set(owner)
    multi = [b for b, o in owner.items() if len(o) > 1]
    if miss:
        errors.append("%d blocks belong to no function, e.g. $%04X" % (len(miss), min(miss)))
    if multi:
        errors.append("%d blocks belong to several functions, e.g. $%04X" % (len(multi), min(multi)))
    entries = {f["entry"] for f in fj["functions"]}
    # every call targets a function entry
    for c in cfg["call_edges"]:
        if c["to"] not in entries:
            errors.append("call from $%04X targets $%04X, not a function entry" % (c["from"], c["to"]))
    # every edge between blocks of different functions goes to an entry (tail call): no jump into the middle of a function
    own = {b: o[0] for b, o in owner.items() if len(o) == 1}
    for e in cfg["edges"]:
        a, b = own.get(e["from"]), own.get(e["to"])
        if a is not None and b is not None and a != b and e["to"] not in entries:
            errors.append("edge $%04X -> $%04X jumps into the middle of function $%04X" % (e["from"], e["to"], b))
    # each function body is connected from its entry
    succ = defaultdict(list)
    for e in cfg["edges"]:
        succ[e["from"]].append(e["to"])
    for f in fj["functions"]:
        body, seen, work = set(f["block_starts"]), set(), [f["entry"]]
        while work:
            x = work.pop()
            if x in seen or x not in body:
                continue
            seen.add(x)
            work += succ[x]
        if seen != body:
            errors.append("function $%04X has blocks not reachable from its entry" % f["entry"])
    tot = (sum(f["blocks"] for f in fj["functions"]), sum(f["instructions"] for f in fj["functions"]), sum(f["bytes"] for f in fj["functions"]))
    if tot != (len(cfg["blocks"]), cfg["instructions"], sum(b["bytes"] for b in cfg["blocks"])):
        errors.append("totals (blocks, instructions, bytes) %s differ from the CFG" % (tot,))
    if fresh["functions"] != fj["functions"]:
        errors.append("partition differs from a fresh build (stale)")
    return errors


def fname(a):
    n = A.CODE_NAMES.get(a)
    return n[0] if n else "L%04X" % a


def report(fj, cfg):
    fs = fj["functions"]
    kinds = Counter(f["kind"] for f in fs)
    print("functions: %d (%d roots, %d subroutines, %d tail functions)" % (len(fs), kinds["root"], kinds["subroutine"], kinds["tail function"]))
    print("coverage: %d blocks, %d instructions, %d bytes; every block in exactly one function" % (sum(f["blocks"] for f in fs), sum(f["instructions"] for f in fs), sum(f["bytes"] for f in fs)))
    print("tail calls (a branch or jump into another function's entry): %d edges between %d function pairs" % (len(fj["tail_calls"]), len(fj["tail_calls"])))
    sizes = sorted(f["bytes"] for f in fs)
    print("size in bytes: median %d, mean %.0f, largest %d, smallest %d" % (sizes[len(sizes) // 2], sum(sizes) / len(sizes), sizes[-1], sizes[0]))
    print("functions with several return points: %d; with none (end in a jump or restart): %d; leaf functions (no calls): %d" % (
        sum(1 for f in fs if f["returns"] > 1), sum(1 for f in fs if f["returns"] == 0), sum(1 for f in fs if not f["callees"])))
    print("non-contiguous functions (code in more than one address range): %d" % sum(1 for f in fs if len(f["ranges"]) > 1))
    print("\nlargest functions (bytes, blocks, calls made, call sites):")
    for f in sorted(fs, key=lambda f: -f["bytes"])[:10]:
        print("  $%04X %-20s %4d bytes %3d blocks  calls %2d  called from %2d sites  ranges %d%s" % (
            f["entry"], fname(f["entry"]) if f["entry"] in A.CODE_NAMES else "", f["bytes"], f["blocks"], len(f["callees"]), f["call_sites"], len(f["ranges"]),
            "  [tail function]" if f["kind"] == "tail function" else ""))
    tf = [f for f in fs if f["kind"] == "tail function"]
    print("\ntail functions created for blocks shared by several routines (%d):" % len(tf))
    for f in tf:
        tc = [c for c in fj["tail_calls"] if c[1] == f["entry"]]
        print("  $%04X  %3d bytes, %2d blocks, entered by tail calls from %s" % (f["entry"], f["bytes"], f["blocks"], ", ".join("$%04X" % c[0] for c in tc[:6]) or "-"))
    print("\nsame entry reached by tail calls from several functions (shared exit code):")
    tcc = Counter(c[1] for c in fj["tail_calls"])
    for t, n in tcc.most_common(6):
        print("  $%04X is entered from %d functions" % (t, n))


def main(argv):
    path, out, do_check, fp = "Pac-Man.a52", os.path.join("analysis", "db"), False, None
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--out":
            out = argv[i + 1]
            i += 1
        elif a == "--check":
            do_check = True
        elif a == "--functions":
            fp = argv[i + 1]
            i += 1
        else:
            path = a
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    jp = fp or os.path.join(out, "functions.json")
    if do_check:
        errs = check(rom, json.load(open(jp)))
        for e in errs[:10]:
            print("FAIL", e)
        print("RESULT:", "function partition verified" if not errs else "PARTITION INVALID (%d problems)" % len(errs))
        return 0 if not errs else 1
    fj, cfg, ins = build(rom)
    os.makedirs(out, exist_ok=True)
    json.dump(fj, open(jp, "w"), indent=1)
    with open(os.path.join(out, "functions.csv"), "w", newline="") as f:
        f.write("entry,kind,bytes,instructions,blocks,returns,call_sites,callees,tail_calls_out,ranges\n")
        for x in fj["functions"]:
            f.write("$%04X,%s,%d,%d,%d,%d,%d,\"%s\",\"%s\",\"%s\"\n" % (x["entry"], x["kind"], x["bytes"], x["instructions"], x["blocks"], x["returns"], x["call_sites"],
                                                                   " ".join("$%04X" % c for c in x["callees"]), " ".join("$%04X" % c for c in x["tail_calls_out"]),
                                                                   " ".join("$%04X-$%04X" % (a, b - 1) for a, b in x["ranges"])))
    report(fj, cfg)
    errs = check(rom, fj)
    for e in errs[:10]:
        print("FAIL", e)
    print("RESULT:", "functions built and self-checked (%s)" % jp if not errs else "SELF-CHECK FAILED")
    return 0 if not errs else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
