#!/usr/bin/env python3
"""Initialisation reconstruction (Stage 61): the start-up of the game replayed in the 6502 simulator and compared with Altirra.

The simulator runs the ROM's own start-up code from the machine state at the firmware hand-over (path A: reset) or from the
title screen after START (path B: new game) to the first arrival at the main loop `$850B`.  It has no interrupts and no
chips, so the effect of the vertical-blank and display-list handlers is not simulated: the comparison with the Altirra state
at the same point excludes exactly the variables those handlers write (from the static write sets).  The sequence of hardware
register writes made by the start-up code is compared with the sequence Altirra recorded.

Usage: python -I tools/startup.py [--check] [--mutations] [--doc]
Runs: `python -I tools/dynamic.py init1`, `snap 699`, `init2` (needs Altirra); results in analysis/step29/.
"""
import os
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import runtime_check as RC  # noqa: E402
import sim6502 as S  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "analysis", "step29")
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
MAIN = 0x850B
HANDLER_RANGES = [(0x85D1, 0x85E5), (0x85A2, 0x85D1), (0x854F, 0x85A2), (0x751C, 0x7550), (0x85E5, 0x8650)]   # VBI, DLI x3, keyboard
HW_LO = 0xC000


def have(*p):
    return os.path.exists(os.path.join(D, *p))


def ram_of(tag):
    return bytearray(open(os.path.join(D, tag, "ram.bin"), "rb").read())


def sim(ram, pc, regs, stop_at, max_steps=3000000):
    mem = {i: b for i, b in enumerate(ram)}
    res = S.run(ROM, pc, regs, {"I": 1}, mem, max_steps=max_steps, stop_at=stop_at)
    final = bytearray(ram)
    for a, v in res.writes.items():
        final[a] = v
    return final, res


def frame_wait_effect(ram):
    """The documented effect of one vertical-blank handler run (F-087): DliStep 0, FrameWait 0, VblCount +1 (to a maximum)."""
    ram[0x20] = 0
    ram[0x4A] = 0
    if not ram[0x4B] & 0x80:
        ram[0x4B] += 1


def interrupt_written():
    """Addresses written by the interrupt handlers (static write sets of the handlers, with the keyboard handler's callees excluded)."""
    S_ = RC.static()
    sig = S_["sig"]
    out = set()
    for e in (0x85D1, 0x85A2, 0x854F, 0x751C):
        if e in sig:
            for w in sig[e]["writes"]:
                k, v = w.split(":")
                if k == "z":
                    out.add(int(v, 16))
    out |= {0x20, 0x4A, 0x4B}
    return out


FIRMWARE_OWNED = {0x01, 0x02, 0x04, 0x08} | set(range(0x11, 0x19))        # RTCLOK, ATRACT, PCOLR0 (banner), pots


def path_a():
    """Hand-over (frame 260, `SEI` done): run to the main loop."""
    ram = bytearray(open(os.path.join(ROOT, "analysis", "step28", "entry", "ram.bin"), "rb").read())
    final, res = sim(ram, 0x8387, {"A": 0x02, "X": 0xFF, "Y": 0x1B}, MAIN)
    return ram, final, res


def path_b():
    """START at the title screen (RAM of frame 699): the key handler's `START` branch, one frame wait, the new-game set-up."""
    ram = ram_of("snap699")
    ram[0xF1], ram[0xF3] = 0x0C, ram[0xF3] + 1           # KeyCode, KeyEvents (the code at $85EF/$85F1)
    ram[0x21] = 0                                          # TitleState (the store at $860C)
    final, res = sim(ram, 0x8497, {"A": 0x00, "X": 0x00, "Y": 0x00}, {0x84CF, MAIN})
    hw = list(res.hw_writes)
    steps = res.steps
    if res.stopped_at == 0x84CF:
        frame_wait_effect(final)
        final2, res2 = sim(final, 0x84D3, res.regs, MAIN)
        hw += res2.hw_writes
        steps += res2.steps
        res2.hw_writes = hw
        res2.steps = steps
        return ram, final2, res2
    return ram, final, res


def altirra_hw(tag, first_frame):
    out = []
    for l in open(os.path.join(D, tag, "log.txt"), errors="replace"):
        p = l.split()
        if len(p) >= 6 and p[0] == "H":
            a, v, pc, f = int(p[1], 16), int(p[2], 16), int(p[3], 16), int(p[4])
            if f >= first_frame and 0x4000 <= pc < 0xC000 and not any(lo <= pc < hi for lo, hi in HANDLER_RANGES):
                out.append((a, v))
    return out


def compare_ram(sim_ram, ref, exclude):
    """Addresses (outside `exclude`, the stack page and the vector area) where the two images differ."""
    return [(a, sim_ram[a], ref[a]) for a in range(0x4000) if sim_ram[a] != ref[a] and a not in exclude and not 0x100 <= a < 0x200]


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    excl = interrupt_written() | FIRMWARE_OWNED
    for tag, path, first, label in (("init1", path_a, 255, "firmware hand-over to the main loop"), ("init2", path_b, 700, "START at the title screen to the main loop")):
        if not (have(tag, "ram.bin") and have("snap699", "ram.bin")):
            continue
        init, final, r = path()
        ref = ram_of(tag)
        diff = compare_ram(final, ref, excl)
        add("S: %s: the simulated RAM equals Altirra's at the first arrival at $850B outside the variables the interrupt handlers write" % label, r.stopped_at == MAIN and not diff,
            "%d instructions, stopped at $%04X, %d of 16,384 bytes differ outside %d excluded addresses %s" % (r.steps, r.stopped_at or 0, len(diff), len(excl), [(hex(a), x, y) for a, x, y in diff[:4]]))
        ah = altirra_hw(tag, first)
        sw = [(a_, v) for a_, v in r.hw_writes]
        first_diff = next(((i, x, y) for i, (x, y) in enumerate(zip(sw, ah)) if x != y), None)
        add("S: %s: the hardware writes of the start-up code equal Altirra's, in order and value" % label, sw == ah and len(ah) > 10,
            "%d writes in the simulator, %d in Altirra%s" % (len(sw), len(ah), "" if sw == ah else ", first difference %s" % (first_diff,)))
    return res


PHASES_A = [(0x8391, "clear the six high-score digits (power-on only; the reset key enters at the next address)"),
            (0x83D4, "video and interrupt set-up: display list blank, vectors VVBLKD/VKYBDF, SKCTL, DMACTL shadow, GRACTL, PMBASE, CONSOL, NMIEN, IRQEN, then `CLI`"),
            (0x83FD, "clear the score line, both RAM character sets ($1800 and $3000, 1 KB each)"),
            (0x8408, "copy the text \"HIGH SCORE\" into the score line"),
            (0x8411, "clear zero page $20-$FF"),
            (0x8418, "TitleState = 1; `$25` = PassCounter - 1"),
            (0x8466, "decoder A: compressed stream 1 into the title master screen $0800 (920 bytes)"),
            (0x848C, "decoder B twice: stream 2 into the RAM font $3000 (808 bytes), stream 3 into $1808 (160 bytes)"),
            (0x8497, "copy 32 glyph bytes into the RAM font $18A8"),
            (0x84C7, "new game or title: clear the game block $28-$47, reset the stack, silence the sound, clear $0400, LevelCount = GameLevel, build the screen from the master copy and the two backups, DLI colour table"),
            (0x8507, "title branch: `TitleState` is not 0, skip the game set-up"),
            (0x850B, "enter the main loop (`FrameWait` = $FF)")]
PHASES_B = [(0x84A1, "clear the game block $28-$47 and reset the stack (`TXS`)"),
            (0x84C7, "silence the sound, clear $0400-$041F, LevelCount = GameLevel, rebuild the screen from the master copy and the two backups, DLI colour table"),
            (0x84CF, "TitleState is 0: set `FrameWait` and wait for one vertical blank"),
            (0x84F0, "display list $9F01, `VDSLST` = DLI handler $854F, PRIOR = $11"),
            (0x84F3, "round set-up `$8DBB`: clear the sprite memory, clear `$5E-$FF`, ghost modes, LevelParams into RoundParams, ghost mode 2, the ten-byte block `$9BB2` into `$5E-$71`, sprite colour"),
            (0x84F6, "new-game set-up `$8E07`: lives 3 for both players, LevelCount from GameLevel, redraw the maze, per-player counters ($3A=15, $48=0, dots 0), silence"),
            (0x8503, "draw the screen for one player (`$8696`) or two (`$86B2`)"),
            (0x8507, "`$24` = 2"),
            (0x850B, "enter the main loop")]


def area_of(a):
    if a < 0x20:
        return "firmware zero page $00-$1F"
    if a < 0x100:
        return "game zero page $20-$FF"
    if 0x200 <= a < 0x210:
        return "RAM vectors"
    for b, n, nm, _ in A.RAM_AREAS:
        if b <= a < b + n:
            return nm
    return "other RAM"


def phase_table(kind):
    """Run the start-up in phases; per phase: instructions, bytes whose value changed (by area), hardware writes."""
    if kind == "A":
        ram = bytearray(open(os.path.join(ROOT, "analysis", "step28", "entry", "ram.bin"), "rb").read())
        pc, regs, phases = 0x8387, {"A": 0x02, "X": 0xFF, "Y": 0x1B}, PHASES_A
    else:
        ram = ram_of("snap699")
        ram[0xF1], ram[0xF3], ram[0x21] = 0x0C, ram[0xF3] + 1, 0
        pc, regs, phases = 0x8497, {"A": 0, "X": 0, "Y": 0}, PHASES_B
    rows = []
    cur = bytearray(ram)
    for stop, text in phases:
        before = bytearray(cur)
        nxt, res = sim(cur, pc, regs, stop)
        if res.stopped_at != stop and not (kind == "B" and stop == 0x84CF):
            rows.append((pc, stop, text, res.steps, {"did not reach": 1}, []))
            break
        if kind == "B" and stop == 0x84CF:
            pass
        changed = Counter(area_of(a) for a in range(0x4000) if nxt[a] != before[a] and not 0x100 <= a < 0x200)
        rows.append((pc, stop, text, res.steps, changed, list(res.hw_writes)))
        cur, regs, pc = nxt, res.regs, stop
        if stop == 0x84CF:
            frame_wait_effect(cur)
            pc = 0x84D3 - 0  # the wait loop is left after the vertical blank
            cur2, res2 = cur, None
    return rows


def hw_text(hw):
    out = []
    for a, v in hw:
        nm = A.hw_name(a, True) or "$%04X" % a
        out.append("%s=$%02X" % (nm, v))
    return ", ".join(out)


def doc():
    for kind, title in (("A", "Path A: firmware hand-over (`$8386`) to the first pass of the title screen"), ("B", "Path B: START on the title screen (`$860C` -> `$8497`) to the first pass of the game")):
        print("### %s" % title)
        print("| From | To | What happens | Instructions | Bytes changed (RAM image, by area) | Hardware writes |")
        print("|---|---|---|---|---|---|")
        tot = 0
        for pc, stop, text, steps, changed, hw in phase_table(kind):
            tot += steps
            ch = "; ".join("%s %d" % (k, v) for k, v in sorted(changed.items(), key=lambda x: -x[1])) or "-"
            print("| `$%04X` | `$%04X` | %s | %d | %s | %s |" % (pc, stop, text, steps, ch, hw_text(hw) or "-"))
        print("Total %d instructions." % tot)
        print()


def main(argv):
    if "--doc" in argv:
        doc()
        return 0
    if "--mutations" in argv:
        out = []
        base = {n: ok for n, ok, _ in checks()}
        global ROM
        saved = ROM

        def lost(label, want):
            now = {n: ok for n, ok, _ in checks()}
            l = [n for n in base if base[n] and not now.get(n, True) and want in n]
            out.append((label, bool(l), l[0][:70] if l else "NOT DETECTED"))
        rom = bytearray(ROM)
        rom[0x23BE] ^= 0x01           # the LDA #$20 at $83BD (PMBASE value)
        ROM = bytes(rom)
        lost("the PMBASE value of the start-up code differs", "hardware writes")
        ROM = saved
        rom = bytearray(ROM)
        rom[0x2421] ^= 0x01         # the LDA #$E1 at $8420: low byte of stream 1
        ROM = bytes(rom)
        lost("the address of the first compressed stream differs", "simulated RAM")
        ROM = saved
        for label, ok, why in out:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:320])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
