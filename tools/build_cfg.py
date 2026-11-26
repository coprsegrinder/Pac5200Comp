#!/usr/bin/env python3
"""Stages 31-33: branches, jump destinations and the control-flow graph (CFG).

Builds the CFG of the 12 code regions of the region database:
  * transfers (Stage 31): every conditional branch, JMP, JSR, RTS, RTI, classified (direction, distance, page crossing, self-loop);
  * destinations (Stage 32): every direct target resolved to a basic block; indirect jumps and computed transfers (push-address-
    and-RTS idiom) are searched for and reported;
  * graph (Stage 33): basic blocks and typed edges (fall-through, taken, jump) plus call edges between routines; routines are the
    roots (entry vector and handlers) and the JSR targets, each with the blocks reachable without following calls.
Output (local, derived; default folder analysis/db/): cfg.json, cfg_blocks.csv, cfg_edges.csv.

Usage: python -I tools/build_cfg.py [rom] [--out analysis/db]          build, self-check and report
       python -I tools/build_cfg.py [rom] --check [--cfg path.json]    verify a saved CFG against the ROM
       python -I tools/build_cfg.py [rom] --dot 8386                   print the routine CFG at that program address as Graphviz DOT
Exit code 0 = built/verified, 1 = failure.
"""
import json
import os
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_regions as B  # noqa: E402
import trace_opcodes as T  # noqa: E402

BASE = 0x6000
COND = {"BPL", "BMI", "BVC", "BVS", "BCC", "BCS", "BNE", "BEQ"}


def decode(rom, db):
    """Instructions of the code regions: list of dicts sorted by program address."""
    out = []
    for r in db["regions"]:
        if r["class"] != "code":
            continue
        o = r["start"]
        while o <= r["end"]:
            op = rom[o]
            name, mode = T.OPS[op]
            ln = T.LEN[mode]
            arg = int.from_bytes(rom[o + 1:o + ln], "little") if ln > 1 else 0
            pc = BASE + o
            ins = {"addr": pc, "len": ln, "op": name, "mode": mode, "arg": arg, "target": None, "kind": "seq"}
            if mode == T.REL:
                ins["kind"] = "cond"
                ins["target"] = (pc + 2 + (arg - 256 if arg >= 128 else arg)) & 0xFFFF
            elif name == "JMP" and mode == T.ABS:
                ins["kind"], ins["target"] = "jmp", arg
            elif name == "JMP":
                ins["kind"] = "jmp_indirect"
            elif name == "JSR":
                ins["kind"], ins["target"] = "jsr", arg
            elif name == "RTS":
                ins["kind"] = "rts"
            elif name == "RTI":
                ins["kind"] = "rti"
            elif name == "BRK":
                ins["kind"] = "brk"
            out.append(ins)
            o += ln
    return out


def build(rom):
    db, _ = B.build(rom)
    ins = decode(rom, db)
    by_addr = {i["addr"]: i for i in ins}
    seeds = db["trace_seeds"]
    # program addresses of the roots (seeds are program addresses already for chip B and chip A mirrors)
    roots = [s for s in seeds]
    # ---- leaders
    leaders = set(roots)
    region_starts = {BASE + r["start"] for r in db["regions"] if r["class"] == "code"}
    leaders |= region_starts
    for k, i in enumerate(ins):
        nxt = i["addr"] + i["len"]
        if i["kind"] == "cond":
            leaders.add(i["target"])
            leaders.add(nxt)
        elif i["kind"] == "jmp":
            leaders.add(i["target"])
        elif i["kind"] == "jsr":
            leaders.add(i["target"])
    unresolved = [i for i in ins if i["target"] is not None and i["target"] not in by_addr]
    # ---- blocks
    blocks = {}  # start addr -> dict
    cur = None
    for k, i in enumerate(ins):
        if cur is None or i["addr"] in leaders:
            cur = {"start": i["addr"], "insns": [], "calls": []}
            blocks[cur["start"]] = cur
        cur["insns"].append(i)
        if i["kind"] == "jsr":
            cur["calls"].append(i["target"])
        last_in_region = (k + 1 == len(ins)) or (ins[k + 1]["addr"] != i["addr"] + i["len"])
        if i["kind"] in ("cond", "jmp", "jmp_indirect", "rts", "rti", "brk") or last_in_region:
            cur["end_kind"] = i["kind"]
            cur = None
    for b in blocks.values():
        last = b["insns"][-1]
        b["end"] = last["addr"]
        b["end_next"] = last["addr"] + last["len"]
        b["bytes"] = b["end_next"] - b["start"]
        b.setdefault("end_kind", last["kind"])
    # ---- edges (intra-procedural) and call edges
    edges, call_edges = [], []
    for b in blocks.values():
        last = b["insns"][-1]
        k = last["kind"]
        if k == "cond":
            edges.append((b["start"], last["target"], "taken"))
            if b["end_next"] in blocks:
                edges.append((b["start"], b["end_next"], "fall"))
        elif k == "jmp":
            edges.append((b["start"], last["target"], "jump"))
        elif k in ("seq", "jsr"):
            if b["end_next"] in blocks:
                edges.append((b["start"], b["end_next"], "fall"))
        for c in b["calls"]:
            call_edges.append((b["start"], c))
    # ---- routines: entry points = roots + JSR targets; body = blocks reachable without calls
    succ = defaultdict(list)
    for s, d, t in edges:
        succ[s].append(d)
    entries = sorted(set(roots) | {c for _, c in call_edges})
    routines = {}
    for e in entries:
        seen, work = set(), [e]
        while work:
            x = work.pop()
            if x in seen or x not in blocks:
                continue
            seen.add(x)
            work += succ[x]
        routines[e] = sorted(seen)
    # ---- reachability with calls from the roots
    reach, work = set(), list(roots)
    callees = defaultdict(list)
    for s, d in call_edges:
        callees[s].append(d)
    while work:
        x = work.pop()
        if x in reach or x not in blocks:
            continue
        reach.add(x)
        work += succ[x] + callees[x]
    cfg = {"rom_sha256": db["rom_sha256"], "roots": roots, "instructions": len(ins),
           "blocks": [{"start": b["start"], "end": b["end"], "next": b["end_next"], "instructions": len(b["insns"]), "bytes": b["bytes"],
                       "ends_with": b["end_kind"], "calls": b["calls"]} for b in sorted(blocks.values(), key=lambda b: b["start"])],
           "edges": [{"from": s, "to": d, "type": t} for s, d, t in sorted(edges)],
           "call_edges": [{"from": s, "to": d} for s, d in sorted(call_edges)],
           "routines": {str(e): body for e, body in routines.items()}, "unreachable_blocks": sorted(set(blocks) - reach),
           "unresolved_targets": [i["addr"] for i in unresolved]}
    return cfg, ins


def check(rom, cfg):
    db, _ = B.build(rom)
    ins = decode(rom, db)
    errors = []
    if cfg["rom_sha256"] != db["rom_sha256"]:
        errors.append("CFG belongs to a different ROM")
    blocks = {b["start"]: b for b in cfg["blocks"]}
    # 1 partition: block instruction counts add up and blocks are contiguous within regions
    if sum(b["instructions"] for b in cfg["blocks"]) != len(ins):
        errors.append("instruction count of the blocks (%d) != code instructions (%d)" % (sum(b["instructions"] for b in cfg["blocks"]), len(ins)))
    if sum(b["bytes"] for b in cfg["blocks"]) != sum(i["len"] for i in ins):
        errors.append("byte count of the blocks differs from the code bytes")
    starts = {i["addr"] for i in ins}
    for b in cfg["blocks"]:
        if b["start"] not in starts or b["end"] not in starts:
            errors.append("block $%04X does not start/end on an instruction" % b["start"])
    # 2 edges
    for e in cfg["edges"]:
        if e["to"] not in blocks:
            errors.append("edge $%04X -> $%04X targets a non-block" % (e["from"], e["to"]))
        if e["type"] == "fall" and e["to"] != blocks[e["from"]]["next"]:
            errors.append("fall-through edge from $%04X does not go to the next block" % e["from"])
    # 3 terminators and edge counts
    out = defaultdict(list)
    for e in cfg["edges"]:
        out[e["from"]].append(e["type"])
    for b in cfg["blocks"]:
        k = b["ends_with"]
        t = sorted(out[b["start"]])
        want = {"cond": ["fall", "taken"], "jmp": ["jump"], "rts": [], "rti": []}.get(k)
        if want is not None and t != want:
            errors.append("block $%04X ends with %s but has edges %s" % (b["start"], k, t))
        if k in ("seq", "jsr") and t != ["fall"]:
            errors.append("block $%04X falls through without exactly one fall edge: %s" % (b["start"], t))
        if k in ("jmp_indirect", "brk"):
            errors.append("block $%04X ends with %s (unexpected)" % (b["start"], k))
    # 4 calls target routine entries that are blocks
    for c in cfg["call_edges"]:
        if c["to"] not in blocks:
            errors.append("call from $%04X targets a non-block $%04X" % (c["from"], c["to"]))
    # 5 reachability
    if cfg["unreachable_blocks"]:
        errors.append("unreachable blocks: %s" % ["$%04X" % a for a in cfg["unreachable_blocks"]][:5])
    if cfg["unresolved_targets"]:
        errors.append("unresolved transfer targets at %s" % ["$%04X" % a for a in cfg["unresolved_targets"]][:5])
    # 6 independent instruction-level reachability: following only instruction successors from the roots reaches every code instruction
    by_addr = {i["addr"]: i for i in ins}
    seen, work = set(), list(cfg["roots"])
    while work:
        a = work.pop()
        if a in seen or a not in by_addr:
            continue
        seen.add(a)
        i = by_addr[a]
        nxt = a + i["len"]
        if i["kind"] == "cond":
            work += [i["target"], nxt]
        elif i["kind"] == "jmp":
            work.append(i["target"])
        elif i["kind"] == "jsr":
            work += [i["target"], nxt]
        elif i["kind"] == "seq":
            work.append(nxt)
    if seen != set(by_addr):
        errors.append("instruction-level reachability reaches %d of %d instructions" % (len(seen), len(by_addr)))
    # 7 consistency with a fresh build
    fresh, _ = build(rom)
    if fresh["blocks"] != cfg["blocks"] or fresh["edges"] != cfg["edges"] or fresh["call_edges"] != cfg["call_edges"]:
        errors.append("CFG differs from a fresh build (stale)")
    return errors


def rts_trick(ins, cfg):
    """RTS preceded (in the same block) by two or more PHA and no PLA: the push-address-and-return idiom."""
    hits = []
    pos = {i["addr"]: k for k, i in enumerate(ins)}
    for b in cfg["blocks"]:
        seq = [i for i in ins if b["start"] <= i["addr"] < b["next"]]
        if seq and seq[-1]["op"] == "RTS":
            pha = sum(1 for i in seq if i["op"] == "PHA")
            pla = sum(1 for i in seq if i["op"] == "PLA")
            if pha >= 2 and pla == 0:
                hits.append(b["start"])
    return hits


def report(rom, cfg, ins):
    blocks = {b["start"]: b for b in cfg["blocks"]}
    print("== Stage 31: transfers ==")
    kinds = Counter(i["kind"] for i in ins)
    print("instructions: %d; conditional branches %d, JMP %d, JSR %d, RTS %d, RTI %d, indirect jumps %d, BRK %d" % (
        len(ins), kinds["cond"], kinds["jmp"], kinds["jsr"], kinds["rts"], kinds["rti"], kinds["jmp_indirect"], kinds["brk"]))
    cond = [i for i in ins if i["kind"] == "cond"]
    back = [i for i in cond if i["target"] <= i["addr"]]
    selfl = [i for i in cond if i["target"] == i["addr"]]
    pagex = [i for i in cond if (i["addr"] + 2) >> 8 != i["target"] >> 8]
    print("conditional branches: %d backward (loops or retries; %d branch to themselves), %d forward, %d cross a page boundary" % (len(back), len(selfl), len(cond) - len(back), len(pagex)))
    print("by mnemonic:", dict(sorted(Counter(i["op"] for i in cond).items())))
    dist = [abs(i["target"] - (i["addr"] + 2)) for i in cond]
    print("branch distance: median %d, maximum %d bytes" % (sorted(dist)[len(dist) // 2], max(dist)))
    jm = [i for i in ins if i["kind"] == "jmp"]
    print("JMP: %d (backward %d, forward %d, into another 8 KB half %d); JSR: %d to %d distinct routines" % (
        len(jm), sum(1 for i in jm if i["target"] <= i["addr"]), sum(1 for i in jm if i["target"] > i["addr"]),
        sum(1 for i in jm if (i["target"] >= 0x8000) != (i["addr"] >= 0x8000)), kinds["jsr"], len({i["target"] for i in ins if i["kind"] == "jsr"})))
    print("\n== Stage 32: destinations ==")
    print("direct transfers: %d, all resolved to an instruction start: %s" % (kinds["cond"] + kinds["jmp"] + kinds["jsr"], "yes" if not cfg["unresolved_targets"] else "NO %s" % cfg["unresolved_targets"][:3]))
    print("indirect jumps (JMP (addr)): %d; push-address-and-RTS idiom: %s" % (kinds["jmp_indirect"], ["$%04X" % a for a in rts_trick(ins, cfg)] or "none found"))
    print("PHA/PLA instructions: %d / %d (balanced register saves in the handlers)" % (sum(1 for i in ins if i["op"] == "PHA"), sum(1 for i in ins if i["op"] == "PLA")))
    print("\n== Stage 33: control-flow graph ==")
    n, e = len(cfg["blocks"]), len(cfg["edges"])
    sizes = [b["instructions"] for b in cfg["blocks"]]
    print("basic blocks: %d (instructions per block: mean %.1f, median %d, maximum %d); edges: %d (fall %d, taken %d, jump %d); call edges: %d" % (
        n, sum(sizes) / n, sorted(sizes)[n // 2], max(sizes), e, sum(1 for x in cfg["edges"] if x["type"] == "fall"),
        sum(1 for x in cfg["edges"] if x["type"] == "taken"), sum(1 for x in cfg["edges"] if x["type"] == "jump"), len(cfg["call_edges"])))
    print("block endings:", dict(Counter(b["ends_with"] for b in cfg["blocks"])))
    print("unreachable blocks (from the 6 roots, following calls): %d" % len(cfg["unreachable_blocks"]))
    routines = {int(k): v for k, v in cfg["routines"].items()}
    print("routines: %d (6 roots + %d call targets)" % (len(routines), len(routines) - 6))
    memb = Counter(b for body in routines.values() for b in body)
    shared = [b for b, c in memb.items() if c > 1]
    print("blocks belonging to more than one routine (shared tails / jumps between routines): %d of %d" % (len(shared), n))
    rows = []
    out = defaultdict(list)
    for x in cfg["edges"]:
        out[x["from"]].append(x["to"])
    for ent, body in routines.items():
        bs = set(body)
        ne = sum(1 for x in cfg["edges"] if x["from"] in bs and x["to"] in bs)
        rows.append((ne - len(bs) + 2, ent, len(bs), ne, sum(blocks[b]["bytes"] for b in body)))
    rows.sort(reverse=True)
    print("cyclomatic complexity (E - N + 2) of the routines: median %d, maximum %d" % (sorted(r[0] for r in rows)[len(rows) // 2], rows[0][0]))
    print("most complex routines (complexity, entry, blocks, edges, bytes):")
    for r in rows[:8]:
        print("  %3d  $%04X  %3d blocks  %3d edges  %4d bytes" % r)
    be = [x for x in cfg["edges"] if x["to"] <= x["from"]]
    print("backward edges between blocks (address order; loop back edges and retries): %d" % len(be))
    st = structure(cfg)
    print("\nroutine structure (dominator analysis per routine):")
    print("  natural-loop back edges (head dominates tail): %d in %d routines; retreating edges that are NOT back edges (irreducible): %d" % (
        st["back_edges"], st["routines_with_loops"], st["irreducible"]))
    print("  entry-point families (routines whose bodies overlap by 50%% or more of the smaller): %d families covering %d entries; largest: %s" % (
        len(st["families"]), sum(len(f) for f in st["families"]), ", ".join("$%04X" % a for a in st["families"][0][:8]) if st["families"] else "-"))
    return rows


def structure(cfg):
    """Dominators, natural loops, irreducible edges per routine, and families of entry points with overlapping bodies."""
    succ = defaultdict(list)
    for e in cfg["edges"]:
        succ[e["from"]].append(e["to"])
    back, irred, loops_in = 0, 0, 0
    bodies = {int(k): set(v) for k, v in cfg["routines"].items()}
    for entry, body in bodies.items():
        nodes = sorted(body)
        # reverse post-order by DFS from the entry
        order, seen, stack = [], set(), [(entry, iter(succ[entry]))]
        seen.add(entry)
        onstack = {entry}
        retreating = []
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
        nb = sum(1 for (s, d) in retreating if d in dom.get(s, ()))
        back += nb
        irred += len(retreating) - nb
        loops_in += 1 if nb else 0
    # families
    ents = sorted(bodies)
    parent = {e: e for e in ents}

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for a in ents:
        for b in ents:
            if a < b:
                inter = len(bodies[a] & bodies[b])
                if inter and inter >= 0.5 * min(len(bodies[a]), len(bodies[b])):
                    parent[find(a)] = find(b)
    fam = defaultdict(list)
    for e in ents:
        fam[find(e)].append(e)
    families = sorted((sorted(v) for v in fam.values() if len(v) > 1), key=lambda v: -len(v))
    return {"back_edges": back, "irreducible": irred, "routines_with_loops": loops_in, "families": families}


def dot(cfg, entry):
    body = set(cfg["routines"][str(entry)])
    blocks = {b["start"]: b for b in cfg["blocks"]}
    lines = ["digraph routine_%04X {" % entry, "  node [shape=box,fontname=monospace];"]
    for a in sorted(body):
        b = blocks[a]
        lines.append('  b%04X [label="$%04X\\n%d insns, %s"];' % (a, a, b["instructions"], b["ends_with"]))
    for e in cfg["edges"]:
        if e["from"] in body and e["to"] in body:
            lines.append('  b%04X -> b%04X [label="%s"];' % (e["from"], e["to"], e["type"]))
    lines.append("}")
    return "\n".join(lines)


def main(argv):
    path, out, do_check, cfgp, dotaddr = "Pac-Man.a52", os.path.join("analysis", "db"), False, None, None
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--out":
            out = argv[i + 1]
            i += 1
        elif a == "--check":
            do_check = True
        elif a == "--cfg":
            cfgp = argv[i + 1]
            i += 1
        elif a == "--dot":
            dotaddr = int(argv[i + 1], 16)
            i += 1
        else:
            path = a
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    jp = cfgp or os.path.join(out, "cfg.json")
    if do_check:
        errs = check(rom, json.load(open(jp)))
        for e in errs[:10]:
            print("FAIL", e)
        print("RESULT:", "CFG verified" if not errs else "CFG INVALID (%d problems)" % len(errs))
        return 0 if not errs else 1
    cfg, ins = build(rom)
    if dotaddr is not None:
        print(dot(cfg, dotaddr))
        return 0
    os.makedirs(out, exist_ok=True)
    json.dump(cfg, open(jp, "w"), indent=1)
    with open(os.path.join(out, "cfg_blocks.csv"), "w", newline="") as f:
        f.write("start,end,instructions,bytes,ends_with,calls\n")
        for b in cfg["blocks"]:
            f.write("$%04X,$%04X,%d,%d,%s,\"%s\"\n" % (b["start"], b["end"], b["instructions"], b["bytes"], b["ends_with"], " ".join("$%04X" % c for c in b["calls"])))
    with open(os.path.join(out, "cfg_edges.csv"), "w", newline="") as f:
        f.write("from,to,type\n")
        for e in cfg["edges"]:
            f.write("$%04X,$%04X,%s\n" % (e["from"], e["to"], e["type"]))
    report(rom, cfg, ins)
    errs = check(rom, cfg)
    for e in errs[:10]:
        print("FAIL", e)
    print("RESULT:", "CFG built and self-checked (%s)" % jp if not errs else "SELF-CHECK FAILED")
    return 0 if not errs else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
