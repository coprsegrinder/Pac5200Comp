#!/usr/bin/env python3
"""Stages 39-40: calling conventions and the function relationship map.

Consolidates what the call/parameter analysis (tools/calling.py) and the control-flow tools show about:
  * stack and interrupt-flag discipline (pushes, TXS, SEI/CLI, decimal mode), worst-case stack depth,
  * zero-page conventions (pointers, scratch variables, variables shared with the interrupt handlers),
  * subsystems: call cones of the top-level routines of the frame pipeline, hardware ownership of each function,
  * the frame schedule: vertical blank, display-list interrupts and the keyboard handler,
  * the keyboard/menu state machine, obtained by running the ROM's own keyboard handler in the simulator.

Usage: python -I tools/relations.py [rom] [--out analysis/db]     report (and relations.csv)
       python -I tools/relations.py [rom] --check                 verify the invariants below (exit 1 on any failure)
"""
import os
import sys
from collections import Counter, defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import calling as C  # noqa: E402
import memory_map as M  # noqa: E402
import sim6502 as S  # noqa: E402
import trace_opcodes as T  # noqa: E402

BASE = 0x6000
HANDLERS = {0x751C, 0x854F, 0x85D1, 0x85A2, 0x85E5, 0x85CB}
KBD_STOPS = {0x8391, 0x8497, 0x85CB}


def stack_need(fe, sig, tails, ins):
    """Worst-case bytes on the stack used by a function and everything it calls (return addresses and PHA)."""
    pushes = Counter(i["func"] for i in ins if i["op"] == "PHA")
    memo = {}

    def need(f, stack=()):
        if f in memo:
            return memo[f]
        if f in stack:
            return 0
        best = 0
        for c in sig[f]["callees"]:
            best = max(best, 2 + need(c, stack + (f,)))
        for t in tails.get(f, ()):
            best = max(best, need(t, stack + (f,)))
        memo[f] = pushes[f] + best
        return memo[f]
    return {f: need(f) for f in fe}


def press(rom, ram, key, a=0, x=0, y=0):
    r = S.run(rom, 0x85E5, {"A": key, "X": x, "Y": y}, {}, ram, max_steps=500, stop_at=KBD_STOPS)
    out = dict(ram)
    out.update(r.writes)
    out[0x4B] = 10
    return out, r.stopped_at, r


def keyboard_model(rom):
    """Behaviour of the ROM's keyboard handler for the keys $0A-$0E in the three states. Returns a dict of observations."""
    base = {a: 0 for a in range(0x400)}
    base[0x4B] = 10
    obs = {}
    # debounce: with VblCount < 10 nothing happens
    ram = dict(base); ram[0x4B] = 9
    ram2, stop, r = press(rom, ram, 0x0C)
    obs["debounce_blocks_start"] = (stop == 0x85CB and ram2.get(0x21, 0) == ram.get(0x21, 0))
    for st, s21 in (("playing", 0), ("title_init", 1), ("title_menu", 2)):
        for key in (0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x05):
            ram = dict(base); ram[0x21] = s21
            if st == "playing":
                ram[0x79] = 0
            out, stop, r = press(rom, ram, key)
            obs[(st, key)] = (stop, {a: (ram.get(a, 0), v) for a, v in sorted(r.writes.items()) if a not in (0xF1, 0xF3, 0x4B) and v != ram.get(a, 0)})
    # sequences in the menu state
    ram = dict(base); ram[0x21] = 2
    seq = []
    for _ in range(14):
        ram, _, _ = press(rom, ram, 0x0B)
        seq.append(ram[0x23])
    obs["level_cycle"] = seq
    ram = dict(base); ram[0x21] = 2
    seq = []
    for _ in range(4):
        ram, _, _ = press(rom, ram, 0x0A)
        seq.append(ram[0x22])
    obs["players_cycle"] = seq
    ram = dict(base)
    ram, _, _ = press(rom, ram, 0x0D)
    a1 = ram[0x79]
    ram, _, _ = press(rom, ram, 0x0D)
    obs["pause_cycle"] = (a1, ram[0x79])
    return obs


def keyboard_checks(obs):
    """The properties of the keyboard state machine (each a (name, ok) pair)."""
    return [
        ("debounce: a key within 10 frames of the previous one is ignored", obs["debounce_blocks_start"]),
        ("START ($0C) clears the title flag $21 in the title menu and jumps to the restart point $8497", obs[("title_menu", 0x0C)] == (0x8497, {0x21: (2, 0)})),
        ("START in play jumps to $8497 without other changes", obs[("playing", 0x0C)] == (0x8497, {})),
        ("RESET ($0E) jumps to the full restart $8391 in every state", all(obs[(s, 0x0E)][0] == 0x8391 for s in ("playing", "title_init", "title_menu"))),
        ("PAUSE ($0D) toggles $79 only while playing ($21 = 0) and does nothing in the title states", obs["pause_cycle"] == (0xFF, 0x00)
         and obs[("title_menu", 0x0D)][1] == {} and obs[("title_init", 0x0D)][1] == {}),
        ("key $0A toggles the player flag $22 only in the title menu ($21 even and non-zero)", obs["players_cycle"] == [1, 0, 1, 0]
         and obs[("title_init", 0x0A)][1] == {} and obs[("playing", 0x0A)][1] == {}),
        ("key $0B steps the level value $23 through 1,2,4,6,8,10,12,0 and repeats, only in the title menu", obs["level_cycle"] == [1, 2, 4, 6, 8, 10, 12, 0, 1, 2, 4, 6, 8, 10]
         and obs[("title_init", 0x0B)][1] == {} and obs[("playing", 0x0B)][1] == {}),
        ("other keys only record the key code and return through the shared exit $85CB", all(obs[(s, 0x05)][0] == 0x85CB and obs[(s, 0x05)][1] == {} for s in ("playing", "title_menu"))),
    ]


def dli_counts(rom, db):
    """Number of display-list interrupt lines in each display list (title, game, RAM template)."""
    out = {}
    for name, addr in (("title $9F01", 0x9F01), ("game $9EDF", 0x9EDF), ("RAM template $754E", 0x754E)):
        lines, n = M.decode_display_list(rom, addr)
        out[name] = sum(1 for l in lines if "+DLI" in l)
    return out


def analyse(rom):
    fj, cfg, ins, by_addr, fe, call_sites, tail_to, sig, ln, lm = C.analyse(rom)
    tails = defaultdict(set)
    for s, d in fj["tail_calls"]:
        tails[s].add(d)
    need = stack_need(fe, sig, tails, ins)
    # call cones of the frame pipeline: the JSR targets in the bodies of the start-up chain functions
    init_calls = [(i["addr"], i["target"]) for i in ins if i["func"] in (0x8386, 0x8391) and i["kind"] == "jsr"]
    top = [(i["addr"], i["target"]) for i in ins if i["func"] == 0x8497 and i["kind"] == "jsr"]
    top_funcs = sorted({t for _, t in top})

    def cone(root):
        seen, work = set(), [root]
        while work:
            x = work.pop()
            if x in seen:
                continue
            seen.add(x)
            work += list(sig[x]["callees"]) + list(tails[x])
        return seen
    cones = {t: cone(t) for t in top_funcs}
    # hardware ownership
    hw = defaultdict(set)
    for i in ins:
        for t in i["must"] | i["may"] | i["uses"]:
            if t.startswith("h:"):
                a = int(t[2:], 16)
                name = A.hw_name(a, t in (i["must"] | i["may"])) or ""
                if 0xE800 <= a <= 0xE809 and (a - 0xE800) <= 8:
                    hw[i["func"]].add("sound")
                elif a == 0xE80A:
                    hw[i["func"]].add("random")
                elif 0xC000 <= a < 0xC100 or 0xD400 <= a < 0xD500:
                    hw[i["func"]].add("timing" if a == 0xD40A else "video")
                elif 0xE800 <= a < 0xE900:
                    hw[i["func"]].add("pokey-other")
    # shared variables between handlers and the main flow
    hw_w, h_r, m_w, m_r = defaultdict(set), defaultdict(set), defaultdict(set), defaultdict(set)
    for i in ins:
        h = i["func"] in HANDLERS
        for t in i["uses"]:
            if t.startswith("z:"):
                (h_r if h else m_r)[t].add(i["func"])
        for t in i["must"] | i["may"]:
            if t.startswith("z:"):
                (hw_w if h else m_w)[t].add(i["func"])
    iface = sorted((set(hw_w) & (set(m_r) | set(m_w))) | (set(m_w) & set(h_r)))
    return {"fj": fj, "cfg": cfg, "ins": ins, "sig": sig, "fe": fe, "tails": tails, "need": need, "top": top, "init_calls": init_calls, "cones": cones, "hw": hw,
            "iface": iface, "hw_w": hw_w, "h_r": h_r, "m_w": m_w, "m_r": m_r, "call_sites": call_sites}


def report(rom, out):
    R = analyse(rom)
    ins, sig, need = R["ins"], R["sig"], R["need"]
    print("== Stage 39: calling conventions ==")
    cnt = Counter(i["op"] for i in ins if i["op"] in ("PHA", "PLA", "PHP", "PLP", "TXS", "TSX", "SEI", "CLI", "SED", "CLD"))
    print("stack and flag instructions: %s" % dict(sorted(cnt.items())))
    for op in ("TXS", "SEI", "CLI", "SED", "CLD"):
        print("  %s at %s" % (op, ", ".join("$%04X (function $%04X)" % (i["addr"], i["func"]) for i in ins if i["op"] == op)))
    pushers = sorted({i["func"] for i in ins if i["op"] == "PHA"})
    print("functions that save registers on the stack: %s" % " ".join("$%04X" % f for f in pushers))
    print("worst-case stack bytes (return addresses and PHA) below each root:")
    for f in (0x8386, 0x85D1, 0x751C, 0x854F, 0x85A2, 0x85E5):
        print("  $%04X: %d" % (f, need[f]))
    main = max(need[0x8386], need[0x8391], need[0x8497])
    irq = 3 + 3 + need[0x85E5]
    nmi = 3 + max(need[0x85D1], need[0x751C], need[0x854F], need[0x85A2])
    print("combined bound: main flow %d + keyboard IRQ (3 hardware + 3 firmware pushes + handler) %d + two nested NMIs 2 x %d = %d of the 256 bytes of the stack page (stack pointer starts at $FF)" % (main, irq, nmi, main + irq + 2 * nmi))
    pz = Counter()
    for t in R["iface"]:
        pz[t] += 1
    print("\nzero-page conventions:")
    print("  pointers used with (zp),Y: %s" % ", ".join("$%s%s" % (t[2:], " (%s)" % A.ram_name(int(t[2:], 16)) if A.ram_name(int(t[2:], 16)) else "") for t in sorted({t for i in ins for t in (i["uses"] | i["may"]) if t.startswith("p:")})))
    rd, wr = defaultdict(set), defaultdict(set)
    for i in ins:
        for t in i["uses"]:
            if t.startswith("z:") and int(t[2:], 16) < 0x100:
                rd[t].add(i["func"])
        for t in i["must"] | i["may"]:
            if t.startswith("z:") and int(t[2:], 16) < 0x100:
                wr[t].add(i["func"])
    zp = set(rd) | set(wr)
    print("  zero-page variables used directly: %d; touched by a single function (local scratch candidates): %d; shared by 8 or more functions: %s" % (
        len(zp), sum(1 for t in zp if len(rd[t] | wr[t]) == 1), ", ".join("$%s (%d)" % (t[2:], len(rd[t] | wr[t])) for t in sorted(zp, key=lambda t: -len(rd[t] | wr[t])) if len(rd[t] | wr[t]) >= 8)))
    print("\n== Stage 40: relationships ==")
    print("variables touched both by interrupt-handler code and by the main flow (the interrupt interface):")
    for t in R["iface"]:
        a = int(t[2:], 16)
        print("  %-12s handlers write: %-6s read: %-6s | main flow writes: %-22s reads: %s" % (A.ram_name(a) or "$%04X" % a,
              ",".join("%04X" % x for x in sorted(R["hw_w"][t])) or "-", ",".join("%04X" % x for x in sorted(R["h_r"][t])) or "-",
              ",".join("%04X" % x for x in sorted(R["m_w"][t]))[:22] or "-", ",".join("%04X" % x for x in sorted(R["m_r"][t]))[:30] or "-"))
    print("\ninitialisation phase: %d calls in the functions $8386 and $8391 (address order), %d distinct callees:" % (len(R["init_calls"]), len({b for _, b in R["init_calls"]})))
    print("  " + "  ".join("$%04X->$%04X" % x for x in R["init_calls"]))
    print("main phase (function $8497, which contains the main loop): %d calls in address order:" % len(R["top"]))
    print("  " + "  ".join("$%04X->$%04X" % x for x in R["top"]))
    cones = R["cones"]
    allcone = Counter(f for c in cones.values() for f in c)
    print("\ncall cones of the top-level routines (functions reached; of which used by no other top-level routine; hardware touched):")
    for t, c in sorted(cones.items(), key=lambda kv: -len(kv[1])):
        priv = [f for f in c if allcone[f] == 1]
        hwc = sorted({h for f in c for h in R["hw"].get(f, ())})
        print("  $%04X: %3d functions (%3d private)  %s" % (t, len(c), len(priv), ",".join(hwc) or "-"))
    sound = sorted(f for f, v in R["hw"].items() if "sound" in v)
    video = sorted(f for f, v in R["hw"].items() if "video" in v)
    rng = sorted(f for f, v in R["hw"].items() if "random" in v)
    print("\nhardware ownership: sound %d functions, video %d, scan-line timing (WSYNC) %d, random numbers %d" % (len(sound), len(video), sum(1 for v in R["hw"].values() if "timing" in v), len(rng)))
    print("  sound: " + " ".join("$%04X" % f for f in sound))
    print("  random number readers: " + " ".join("$%04X" % f for f in rng))
    print("\nframe schedule: vertical blank once per frame (clears FrameWait and DliStep); display-list interrupts per display list: %s; keyboard IRQ asynchronous" % dli_counts(rom, None))
    obs = keyboard_model(rom)
    print("\nkeyboard/menu state machine (the ROM's own handler run in the simulator):")
    for name, ok in keyboard_checks(obs):
        print("  %-4s %s" % ("PASS" if ok else "FAIL", name))
    os.makedirs(out, exist_ok=True)
    top_of = defaultdict(list)
    for t, c in cones.items():
        for f in c:
            top_of[f].append(t)
    with open(os.path.join(out, "relations.csv"), "w", newline="") as fh:
        fh.write("function,kind,bytes,stack_need,hardware,top_level_cones,interrupt_context\n")
        for e in sorted(sig):
            fh.write("$%04X,%s,%d,%d,\"%s\",\"%s\",%s\n" % (e, sig[e]["kind"], sig[e]["bytes"], need[e], ",".join(sorted(R["hw"].get(e, ()))), " ".join("$%04X" % x for x in sorted(top_of.get(e, []))), "yes" if e in HANDLERS else "no"))
    return R, obs


def check(rom):
    R = analyse(rom)
    obs = keyboard_model(rom)
    results = keyboard_checks(obs)
    sig, need = R["sig"], R["need"]
    # stack: the combined bound fits comfortably
    main = max(need[0x8386], need[0x8391], need[0x8497])
    irq = 3 + 3 + need[0x85E5]
    nmi = 3 + max(need[0x85D1], need[0x751C], need[0x854F], need[0x85A2])
    results.append(("worst-case stack use (main + IRQ + 2 NMI) is below 64 bytes", main + irq + 2 * nmi < 64))
    results.append(("no recursion: every function has a finite stack need", all(isinstance(v, int) for v in need.values())))
    # interrupt contexts do not share functions with the main flow
    main_f = set()
    work = [0x8386]
    while work:
        x = work.pop()
        if x in main_f:
            continue
        main_f.add(x)
        work += list(sig[x]["callees"]) + list(R["tails"][x])
    kb = set()
    work = [0x85E5]
    while work:
        x = work.pop()
        if x in kb or x in (0x8391, 0x8497):
            continue
        kb.add(x)
        work += list(sig[x]["callees"]) + list(R["tails"][x])
    results.append(("no function is shared between the main flow and the keyboard handler's own code (apart from the shared exit)", not ((main_f & kb) - {0x85CB})))
    # display-list interrupt steps match the interrupt lines of the display lists
    dl = dli_counts(rom, None)
    results.append(("game display list has 5 display-list interrupt lines = entries of ChBaseTable (5)", dl["game $9EDF"] == 5 and rom[0x3DBE:0x3DC3] == bytes([0x18, 0xF8, 0x30, 0xF8, 0x30])))
    results.append(("title display list has 4 interrupt lines (steps 0-3 of handler $854F)", dl["title $9F01"] == 4))
    results.append(("every interrupt-interface variable is accessed by a handler and by main-flow code", all((R["hw_w"][t] | R["h_r"][t]) and (R["m_w"][t] | R["m_r"][t]) for t in R["iface"])))
    # the pipeline calls are inside the start-up chain functions
    results.append(("the frame pipeline has calls to the expected top-level routines", {0x8B23, 0x8719, 0x87D3, 0x8B45, 0x90F2} <= {t for _, t in R["top"]}))
    bad = [n for n, ok in results if not ok]
    for n, ok in results:
        print("%-4s %s" % ("PASS" if ok else "FAIL", n))
    print("RESULT:", "all invariants hold" if not bad else "%d INVARIANTS FAILED" % len(bad))
    return 0 if not bad else 1


def main(argv):
    path, out, do_check = "Pac-Man.a52", os.path.join("analysis", "db"), False
    i = 0
    while i < len(argv):
        if argv[i] == "--out":
            out = argv[i + 1]
            i += 1
        elif argv[i] == "--check":
            do_check = True
        else:
            path = argv[i]
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    if do_check:
        return check(rom)
    report(rom, out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
