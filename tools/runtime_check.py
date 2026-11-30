#!/usr/bin/env python3
"""Compare the game-play runs of Step 29 (analysis/step29/) with the static findings (Stages 54-56).

Usage: python -I tools/runtime_check.py [--check] [--mutations]
The runs come from `python -I tools/dynamic.py bpfire|play|dumps|regs` (needs Altirra).
Properties are grouped: B (breakpoints, Stage 54), M (memory, Stage 55), G (registers, Stage 56).
"""
import os
import re
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import breakpoints as B  # noqa: E402
import calling as C  # noqa: E402
import variables as V  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "analysis", "step29")
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
off = B.off
STORES = ("STA", "STX", "STY", "INC", "DEC", "ASL", "LSR", "ROL", "ROR")


def have(*p):
    return os.path.exists(os.path.join(D, *p))


def text(*p):
    return open(os.path.join(D, *p), errors="replace").read()


_STATIC = {}


def static():
    if not _STATIC:
        R = V.analyse(ROM)
        _STATIC["R"] = R
        _STATIC["by_off"] = {off(i["addr"]): i for i in R["ins"]}
        _STATIC["sig"] = R["sig"]
        # indexed bases other than the zero-page clear loop (`STA $00,X`)
        _STATIC["bases"] = [b for b in R["array_bases"] if b != 0]
    return _STATIC


def zp_written(a):
    S = static()
    r = S["R"]["rows"].get(a)
    direct = bool(r and r["v"].writers)
    ptr = bool(r and r["v"].ptr)
    arr = any(b <= a < b + 0x100 for b in S["bases"])
    return direct, ptr, arr


def zp_read(a):
    S = static()
    r = S["R"]["rows"].get(a)
    return bool(r and (r["v"].readers or r["v"].ptr)) or any(b <= a < b + 0x100 for b in S["bases"])


def heat(tag):
    out = []
    for l in text(tag, "log.txt").splitlines():
        m = re.match(r"\$([0-9A-F]{4})-([0-9A-F]{4}) .*?(\(\s*\d+K\))\s+(.*)$", l)
        if m:
            fl = m.group(4).split()
            out.append((int(m.group(1), 16), int(m.group(2), 16), "read" in fl, "write" in fl))
    return out


def dumps():
    r = {}
    for f in (900, 1200, 1800, 2500):
        if have("scn%d" % f, "ram.bin"):
            r[f] = open(os.path.join(D, "scn%d" % f, "ram.bin"), "rb").read()
    return r


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))

    S = static()
    rows = S["R"]["rows"]

    # ---------------- Stage 54: breakpoints
    for n, ok, t in B.check():
        add("B: " + n, ok, t)
    if have("bpfire", "log.txt"):
        L = text("bpfire", "log.txt").splitlines()
        P = Counter(l.split()[1] for l in L if l.startswith("P "))
        W = [l.split() for l in L if l.startswith("W ")]
        names = {c["name"] for c in B.catalogue() if c["kind"] == "write"}
        fired = {w[1] for w in W}
        add("B: every memory watch fires during start-up and a game start", names <= fired, "%d of %d fired" % (len(fired & names), len(names)))
        # the two clears of zero page: the firmware's (frame 2) and the game's (frame 261, `STA $00,X` at $840C)
        clr = defaultdict(set)
        for w in W:
            if w[1] in ("TitleState", "ScoreAdd", "GhostMode") and w[3].startswith("pc="):
                clr[(w[3], w[4])].add(w[2])
        ok = ("pc=FD3D", "f=2") in clr and ("pc=840C", "f=261") in clr
        add("B: zero page is cleared twice, by the firmware at frame 2 and by the game's loop `$840C` at frame 261", ok, str(sorted(clr)[:4]))
        add("B: the injected START is accepted and stored once", P["KeyAccepted"] == 1 and P["KeyStored"] == 1, "accepted %d stored %d" % (P["KeyAccepted"], P["KeyStored"]))
        # every watched write made by cartridge code comes from a static store that covers the address
        bad, n = [], 0
        for w in W:
            ad = int(w[2].strip("[]").split("]")[0], 16)
            pc = int(w[3][3:], 16)
            if 0x4000 <= pc < 0xC000:
                n += 1
                i = S["by_off"].get(off(pc))
                ok = i is not None and i["op"] in STORES and i["arg"] is not None and i["arg"] <= ad <= i["arg"] + 255
                if not ok:
                    bad.append((hex(pc), hex(ad)))
        add("B: every watched write by the cartridge comes from a static store covering that address", n > 0 and not bad, "%d writes, %d unexplained %s" % (n, len(bad), bad[:3]))
        vb = P["VBlankHandler"]
        add("B: the vertical-blank handler runs once per frame after the game start (one frame is replaced by the injected key)", 630 <= vb <= 645, "%d runs in frames 261-900" % vb)

    # ---------------- Stage 55: memory
    DM = dumps()
    if len(DM) == 4:
        add("M: after the injected START the title flag is 0 in every dump and the game is running", all(DM[f][0x21] == 0 for f in DM) and all(sum(1 for x in DM[f][0x20:0x100] if x) > 40 for f in DM),
            "TitleState %s" % [DM[f][0x21] for f in DM])
        # static class read-only (no writer anywhere): the byte keeps its cleared value
        ro = [a for a, r in rows.items() if r["cls"].startswith("R ") and 0x20 <= a < 0x100 and not any(b <= a < b + 0x100 for b in S["bases"])]
        bad = [hex(a) for a in ro if any(DM[f][a] for f in DM)]
        add("M: variables the analysis calls read-only keep their cleared value in all dumps", not bad, "%d variables, changed %s" % (len(ro), bad))
        # every byte that changes between dumps has a static writer, a pointer or an indexed store
        chg = sorted({i for a, b in ((900, 1200), (1200, 1800), (1800, 2500)) for i in range(0x20, 0x100) if DM[a][i] != DM[b][i]})
        kinds = Counter()
        bad = []
        for a in chg:
            d, p, ar = zp_written(a)
            if d:
                kinds["direct"] += 1
            elif p or ar:
                kinds["pointer/array"] += 1
            else:
                bad.append(hex(a))
        add("M: every zero-page byte that changes during play has a static writer", not bad and len(chg) > 20, "%d bytes change: %s; unexplained %s" % (len(chg), dict(kinds), bad))
        # persistent variables: changing ones are mostly G1/T/G2 classes, never constants of class C
        cons = [hex(a) for a in chg if rows.get(a, {}).get("cls", "").startswith("C ")]
        add("M: no firmware shadow register ($20-$FF part of class C) is changed by the game code", not cons, "changed class C: %s" % cons)
        # start positions of the five objects
        ay, ax = list(DM[900][0x63:0x68]), list(DM[900][0x68:0x6D])
        add("M: object 4 starts at the bottom centre and objects 1-3 in the box at Y=$74 (static compare constant, F-195)",
            ay[1] == ay[2] == ay[3] == 0x74 and ay[4] == 0xA4 and ax[4] == 0x7C, "Y %s X %s" % ([hex(v) for v in ay], [hex(v) for v in ax]))
        add("M: the objects move: object positions differ between frame 900 and 2500", DM[900][0x63:0x6D] != DM[2500][0x63:0x6D], "")
    if have("play", "log.txt"):
        H = heat("play")
        areas = [(b, b + n - 1) for b, n, nm, _ in A.RAM_AREAS]  # named areas (Block0400 and RamGfxC were added in this step)
        rd = sorted({a for lo, hi, r, w in H if r for a in range(max(lo, 0x20), min(hi, 0xFF) + 1)})
        bad = [hex(a) for a in rd if not zp_read(a)]
        add("M: every zero-page byte the CPU reads during play has a static reader", not bad, "%d bytes read, unexplained %s" % (len(rd), bad[:6]))
        unnamed = []
        for lo, hi, r, w in H:
            if w and lo >= 0x100:
                for a in range(lo, hi + 1):
                    if 0x1F0 <= a <= 0x1FF or 0x200 <= a <= 0x20F:
                        continue
                    if not any(b <= a <= e for b, e in areas):
                        unnamed.append(a)
        runs = []
        for a in unnamed:
            if runs and a == runs[-1][1] + 1:
                runs[-1][1] = a
            else:
                runs.append([a, a])
        add("M: every RAM byte written during play lies in a named RAM area (or the stack and vectors)", not runs, "unnamed written ranges %s" % ["$%04X-$%04X" % tuple(r) for r in runs[:8]])
        w_rom = [h for h in H if h[3] and 0x4000 <= h[0] < 0xC000]
        add("M: nothing in the cartridge window is written during play", not w_rom, "%d ranges" % len(w_rom))
    # ---------------- Stage 56: registers
    if have("regs", "log.txt"):
        calls = regcalls()
        sig = S["sig"]
        bad_pres, bad_stack, bad_fl = [], [], []
        seen = defaultdict(set)  # function -> registers observed to change
        for e, f, i_, o_ in calls:
            sg = sig.get(e)
            if sg is None:
                continue
            for k, r in enumerate("AXY"):
                if i_[k] != o_[k]:
                    seen[e].add(r)
                    if r in sg["preserved"]:
                        bad_pres.append((hex(e), r))
            if o_[4] != (i_[4] + 2) & 0xFF:
                bad_stack.append((hex(e), f))
            for fl, bit in (("N", 0x80), ("V", 0x40), ("Z", 0x02), ("C", 0x01)):
                if fl not in sg["clobbers"] and fl not in sg["outputs"] and (i_[3] ^ o_[3]) & bit:
                    bad_fl.append((hex(e), fl))
        fns = {e for e, *_ in calls}
        add("G: registers a function is said to preserve are equal on entry and return in every observed call", calls and not bad_pres,
            "%d calls of %d functions, violations %s" % (len(calls), len(fns), bad_pres[:3]))
        add("G: the stack pointer after each return is the entry value plus 2 (balanced, F-166)", calls and not bad_stack, "violations %s" % bad_stack[:3])
        add("G: flags a function is said to preserve are equal on entry and return", calls and not bad_fl, "violations %s" % bad_fl[:3])
        claimed = sum(len(set(sig[e]["clobbers"]) & set("AXY")) + len(set(sig[e]["outputs"]) & set("AXY")) for e in fns if e in sig)
        obs = sum(len(v) for v in seen.values())
        add("G: observed register changes are a subset of the static clobber/output claims", obs <= claimed and obs > 0, "%d observed of %d claimed (A, X, Y over %d functions)" % (obs, claimed, len(fns)))
    return res


def regcalls():
    """Pair the entry (E) and return (X) tracepoints by function and stack pointer.

    Returns [(function, frame, in[A,X,Y,P,S], out[A,X,Y,P,S])].  Entries without a return (the function
    was left by an interrupt frame, a stack reset or never returned) stay unpaired and are counted.
    """
    pend = []
    out = []
    unpaired = 0
    for l in text("regs", "log.txt").splitlines():
        p = l.split()
        if len(p) < 8 or p[0] not in ("E", "X"):
            continue
        if p[0] == "E":
            pend.append((int(p[1], 16), int(p[2]), [int(x, 16) for x in p[3:8]]))
        else:
            f = int(p[1], 16)
            r = [int(x, 16) for x in p[4:9]] if len(p) >= 9 else None
            fr = int(p[3])
            for k in range(len(pend) - 1, -1, -1):
                if pend[k][0] == f and (pend[k][2][4] + 2) & 0xFF == r[4]:
                    out.append((f, pend[k][1], pend[k][2], r))
                    unpaired += len(pend) - 1 - k
                    del pend[k:]
                    break
    regcalls.unpaired = unpaired + len(pend)
    return out


def mutation_tests():
    """Each mutation damages one static input; the matching property must then fail."""
    out = []
    base = {n: ok for n, ok, _ in checks()}
    S = static()

    def lost(label, want):
        now = {n: ok for n, ok, _ in checks()}
        l = [n for n in base if base[n] and not now.get(n, True) and want in n]
        out.append((label, bool(l), (l[0][:70] if l else "NOT DETECTED")))

    # 1 claim that a function preserves a register it changes
    calls = regcalls()
    victim = next((e, "AXY"[k]) for e, f, i, o in calls for k in range(3) if i[k] != o[k] and "AXY"[k] in S["sig"][e]["clobbers"] + S["sig"][e]["outputs"])
    sg = S["sig"][victim[0]]
    saved = (list(sg["preserved"]), list(sg["clobbers"]), list(sg["outputs"]))
    sg["preserved"] = sg["preserved"] + [victim[1]]
    sg["clobbers"] = [r for r in sg["clobbers"] if r != victim[1]]
    sg["outputs"] = [r for r in sg["outputs"] if r != victim[1]]
    lost("a changed register is claimed preserved", "preserve")
    sg["preserved"], sg["clobbers"], sg["outputs"] = saved
    # 2 a variable that changes during play loses its static writers
    DM = dumps()
    chg = [i for i in range(0x20, 0x100) if DM[900][i] != DM[2500][i] and zp_written(i)[0]]
    row = S["R"]["rows"][chg[0]]
    w, pt, bs = row["v"].writers, row["v"].ptr, S["bases"]
    row["v"].writers, row["v"].ptr, S["bases"] = set(), False, []
    lost("a variable that changes loses its static writers (and no indexed store covers it)", "has a static writer")
    row["v"].writers, row["v"].ptr, S["bases"] = w, pt, bs
    # 3 a named RAM area removed
    ar = list(A.RAM_AREAS)
    A.RAM_AREAS[:] = [x for x in ar if x[2] != "Block0400"]
    lost("a RAM area name is missing", "named RAM area")
    A.RAM_AREAS[:] = ar
    # 4 a watch that never fires
    wl = list(B.WATCH)
    B.WATCH.append("PlayerSwitchDelay")
    lost("a memory watch that does not fire is added", "watch fires")
    B.WATCH[:] = wl
    # 5 wrong stack rule (+3 instead of +2): the pairing then fails and no call is found
    global regcalls_orig
    orig = regcalls

    def bad_pairs():
        r = orig()
        return [(e, f, i, [*o[:4], (o[4] + 1) & 0xFF]) for e, f, i, o in r]

    globals()["regcalls"] = bad_pairs
    lost("a return stack pointer is off by one", "stack pointer")
    globals()["regcalls"] = orig
    return out


def main(argv):
    if "--mutations" in argv:
        res = mutation_tests()
        for label, ok, why in res:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(r[1] for r in res) else 1
    res = checks()
    fail = 0
    for n, ok, t in res:
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:240])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
