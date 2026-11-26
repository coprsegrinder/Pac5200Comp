#!/usr/bin/env python3
"""Stage 25: catalogue of code entry points (roots and subroutines) and the call graph.

Roots: the cartridge entry vector and the handler addresses installed by the game. Subroutines: every JSR target.
For each routine the tool walks its body (following branches and JMPs, not JSRs) and records size, callees, callers, and whether it
touches hardware registers. Call-graph depth and the set of subroutines reachable from each root are reported.

Usage: python -I tools/subroutines.py [rom] [--csv path]    Exit code 0 (report), 1 for a wrong-size file.
"""
import os
import sys
from collections import defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402

VEC_NAMES = {0x204: "VVBLKD deferred VBI handler", 0x206: "VDSLST display-list interrupt handler", 0x20A: "VKEYPD keyboard handler"}


def walk(rom, start):
    """Body of the routine at CPU address `start`: offsets of instructions, JSR targets, hardware-touching count, exits."""
    body, callees, hw, exits = set(), [], 0, []
    work = [start]
    seen_off = set()
    while work:
        pc = work.pop()
        while True:
            off = T.cpu_to_offset(pc)
            if off is None or off in seen_off:
                break
            seen_off.add(off)
            op = rom[off]
            if op not in T.OPS:
                break
            name, mode = T.OPS[op]
            ln = T.LEN[mode]
            body.add(off)
            arg = int.from_bytes(rom[off + 1:off + ln], "little") if ln > 1 else 0
            if ln == 3 and name not in ("JMP", "JSR") and 0xC000 <= arg < 0xF800:
                hw += 1
            if name == "JSR":
                callees.append(arg)
            nxt = pc + ln
            if mode == T.REL:
                work.append((nxt + (arg - 256 if arg >= 128 else arg)) & 0xFFFF)
            elif name == "JMP" and mode == T.ABS:
                work.append(arg)
                break
            elif name == "JMP" or name in ("RTS", "RTI"):
                exits.append(name)
                break
            pc = nxt
    size = sum(T.LEN[T.OPS[rom[o]][1]] for o in body)
    return {"insns": len(body), "bytes": size, "callees": sorted(set(callees)), "hw": hw, "exits": exits}


def main(argv):
    path, csvp = "Pac-Man.a52", None
    i = 0
    while i < len(argv):
        if argv[i] == "--csv":
            csvp = argv[i + 1]
            i += 1
        else:
            path = argv[i]
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    insns, problems, notes, seeds = T.full_trace(rom)
    offs = sorted(insns)
    callers = defaultdict(list)
    for o in offs:
        pc, op, ln = insns[o]
        if T.OPS[op][0] == "JSR":
            callers[int.from_bytes(rom[o + 1:o + 3], "little")].append(T.canon(o))
    vecs = dict()
    for vec, addr in T.auto_seeds(rom, insns, with_vectors=True):
        vecs[addr] = VEC_NAMES.get(vec & ~1, "handler")
    roots = {seeds[0]: "game start-up (entry vector $BFFE)"}
    roots.update({a: "%s (installed by the game)" % n for a, n in vecs.items()})
    routines = {}
    for a in list(roots) + list(callers):
        if a not in routines:
            routines[a] = walk(rom, a)
    # canonical key: file offset (mirror addresses are the same routine)
    canon_of = {}
    for a in routines:
        canon_of.setdefault(T.cpu_to_offset(a), a)
    merged = {}
    for a, r in routines.items():
        k = canon_of[T.cpu_to_offset(a)]
        if k not in merged:
            merged[k] = dict(r)
            merged[k]["callers"] = []
            merged[k]["aliases"] = []
        if a != k:
            merged[k]["aliases"].append(a)
    for a, cs in callers.items():
        merged[canon_of[T.cpu_to_offset(a)]]["callers"] += cs
    print("entry points: %d roots, %d distinct subroutines (JSR targets; mirror aliases merged: %d)" % (len(roots), len(callers), len(routines) - len(merged)))
    # call graph depth and reachability
    def resolve(a):
        return canon_of.get(T.cpu_to_offset(a), a)
    graph = {k: [resolve(c) for c in r["callees"]] for k, r in merged.items()}
    depth_memo = {}

    def depth(k, stack=()):
        if k in stack:
            return 0
        if k in depth_memo:
            return depth_memo[k]
        d = 1 + max([depth(c, stack + (k,)) for c in graph.get(k, [])] or [0])
        depth_memo[k] = d
        return d

    def reach(k, seen=None):
        seen = set() if seen is None else seen
        for c in graph.get(k, []):
            if c not in seen:
                seen.add(c)
                reach(c, seen)
        return seen

    print("\nroots:")
    reach_sets = {}
    for a, label in roots.items():
        k = resolve(a)
        r = merged[k]
        reach_sets[k] = reach(k)
        print("  $%04X  %-52s %4d instructions, %5d bytes, calls %2d subroutines directly, %2d in total, call depth %d" % (
            a, label, r["insns"], r["bytes"], len(r["callees"]), len(reach_sets[k]), depth(k)))
    subs = [k for k in merged if k in {resolve(c) for c in callers}]
    leaf = [k for k in subs if not graph[k]]
    print("\nsubroutines: %d (leaf routines that call nothing: %d); deepest call chain from any routine: %d" % (len(subs), len(leaf), max(depth(k) for k in subs)))
    users = defaultdict(set)
    for ra, rs in reach_sets.items():
        for s in rs:
            users[s].add(ra)
    shared = [s for s in subs if len(users[s]) >= 2]
    print("subroutines reachable from at least 2 roots (shared helpers): %d; from exactly 1 root: %d; from no root (called only via unreached/indirect paths): %d" % (
        len(shared), sum(1 for s in subs if len(users[s]) == 1), sum(1 for s in subs if not users[s])))
    print("\nmost-called subroutines (calls, size in bytes, touches hardware):")
    for k in sorted(subs, key=lambda k: -len(merged[k]["callers"]))[:12]:
        r = merged[k]
        print("  $%04X  %2d calls  %4d bytes  hw=%-2d %s" % (k, len(r["callers"]), r["bytes"], r["hw"], "leaf" if not graph[k] else "calls %d" % len(graph[k])))
    print("\nlargest routines by bytes:")
    for k in sorted(merged, key=lambda k: -merged[k]["bytes"])[:8]:
        r = merged[k]
        print("  $%04X  %4d bytes  %3d instructions  calls %d" % (k, r["bytes"], r["insns"], len(graph[k])))
    if csvp:
        with open(csvp, "w", newline="") as f:
            f.write("address,aliases,kind,bytes,instructions,calls,called_by,touches_hardware,callees\n")
            for k in sorted(merged):
                r = merged[k]
                kind = "root: " + roots[k] if k in roots else "subroutine"
                f.write("$%04X,%s,\"%s\",%d,%d,%d,%d,%d,\"%s\"\n" % (k, " ".join("$%04X" % a for a in r["aliases"]), kind, r["bytes"], r["insns"],
                                                                  len(r["callers"]), len(r["callers"]), r["hw"], " ".join("$%04X" % c for c in graph[k])))
        print("wrote", csvp)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
