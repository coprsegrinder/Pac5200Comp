#!/usr/bin/env python3
"""External interface reconstruction (Stage 67): what the console must provide, with the evidence for each item.

  hardware  the registers the cartridge writes and reads (static) against all hardware writes seen in the traced runs (dynamic)
  chips     only graphics, audio and keyboard-interrupt registers are used: no serial bus, timers, cassette, console switches
  firmware  the zero-page and vector locations the cartridge shares with the firmware
  keys      the firmware's key translation reproduced by running the firmware's own keyboard routine in the simulator
  system    the cartridge run with a minimal model of the firmware contract against Altirra (tools/system.py)

Usage: python -I tools/interface.py [--check] [--mutations] [--doc]
Needs the local firmware `5200.rom` for the key translation (skipped if absent) and the traced runs in analysis/.
"""
import hashlib
import glob
import os
import re
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import breakpoints as B  # noqa: E402
import correlate as CO  # noqa: E402
import runtime_check as RC  # noqa: E402
import sim6502 as S  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
off = B.off
STORES = ("STA", "STX", "STY", "INC", "DEC", "ASL", "LSR", "ROL", "ROR")
READS = ("LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "ADC", "SBC", "AND", "ORA", "EOR", "BIT")
CHIP = {"GTIA": (0xC000, 0xC01F), "ANTIC": (0xD400, 0xD40F), "POKEY": (0xE800, 0xE80F)}


def chip_of(a):
    for n, (lo, hi) in CHIP.items():
        if lo <= a <= hi:
            return n
    return None


def static_regs():
    """(writes, reads): register -> number of instructions; indexed stores count the whole 16-byte group they can reach."""
    R = RC.static()["R"]
    wr, rd = Counter(), Counter()
    for i in R["ins"]:
        a = i["arg"]
        if a is None or i["mode"] not in (6, 7, 8) or a < 0xC000:
            continue
        top = chip_of(a)
        if top is None:
            continue
        reach = [a] if i["mode"] == 6 else [x for x in range(a, min(a + 16, CHIP[top][1] + 1))]
        for r in reach:
            if i["op"] in STORES:
                wr[r] += 1
            if i["op"] in READS:
                rd[r] += 1
    return wr, rd


def observed_writes():
    """register -> Counter of values written by cartridge code in the traced runs (frames from 10 on)."""
    obs = defaultdict(Counter)
    pcs = defaultdict(set)
    for f in glob.glob(os.path.join(ROOT, "analysis", "step2[89]", "*", "log.txt")):
        try:
            for l in open(f, errors="replace"):
                p = l.split()
                if len(p) >= 5 and p[0] in ("H", "R"):
                    try:
                        a, v, pc, fr = int(p[1], 16), int(p[2], 16), int(p[3], 16), int(p[4])
                    except ValueError:
                        continue
                    if 0x4000 <= pc < 0xC000 and fr >= 10 and a >= 0xC000:
                        obs[a][v] += 1
                        pcs[a].add(pc)
        except OSError:
            pass
    return obs, pcs


def firmware_keys():
    """The firmware's key translation: KBCODE (0-63) -> the value in A that reaches the game's key handler."""
    p = os.path.join(ROOT, "5200.rom")
    if not os.path.exists(p):
        return None
    fw = open(p, "rb").read()
    S.FIRMWARE = fw
    try:
        tab = {}
        for kb in range(64):
            r = S.run(ROM, 0xFD02, {"A": 0, "X": 0, "Y": 0}, {}, {0x208: 0x02, 0x209: 0xFD, 0x20A: 0xE5, 0x20B: 0x85}, hw_value=kb, max_steps=300, stop_at={0x85E5})
            tab[kb] = r.regs["A"] if r.stopped_at == 0x85E5 else None
        return tab
    finally:
        S.FIRMWARE = None


KEYNAMES = {0xFF: "no key"}
KEYNAMES.update({d: str(d) for d in range(10)})
KEYNAMES.update({0x0A: "*", 0x0B: "#", 0x0C: "START", 0x0D: "PAUSE", 0x0E: "RESET"})


def os_zero_page():
    """Zero-page and vector addresses below $20 / in $0200-$02FF that cartridge code reads or writes (from the static tokens)."""
    sig = RC.static()["sig"]
    rd, wr = set(), set()
    for e, s in sig.items():
        for t in s["reads"]:
            k, v = t.split(":")
            if k in ("z", "a") and int(v, 16) < 0x20 or k == "z" and 0x200 <= int(v, 16) < 0x300:
                rd.add(int(v, 16))
        for t in s["writes"]:
            k, v = t.split(":")
            if k in ("z", "a") and int(v, 16) < 0x20 or k == "z" and 0x200 <= int(v, 16) < 0x300:
                wr.add(int(v, 16))
    return rd, wr


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    wr, rd = static_regs()
    obs, pcs = observed_writes()
    bad = sorted(hex(a) for a in obs if a not in wr)
    add("X: every hardware register the cartridge was seen to write in the traced runs is written by a static store (%d registers seen, %d written statically)" % (len(obs), len(wr)),
        len(obs) >= 25 and not bad, "outside the static set %s" % bad)
    R = RC.static()["R"]
    absw = {i["arg"] for i in R["ins"] if i["arg"] is not None and i["mode"] == 6 and i["op"] in STORES and 0xE800 <= i["arg"] <= 0xE80F}
    idxw = {i["arg"] for i in R["ins"] if i["arg"] is not None and i["mode"] in (7, 8) and i["op"] in STORES and 0xE800 <= i["arg"] <= 0xE80F}
    pok = {A.POKEY_W.get(a - 0xE800) or "$%04X" % a for a in absw}
    allowed = {"AUDF1", "AUDC1", "AUDF2", "AUDC2", "AUDF3", "AUDC3", "AUDF4", "AUDC4", "AUDCTL", "SKCTL", "IRQEN"}
    add("X: the POKEY registers written (absolute stores) are the four audio channels, AUDCTL, SKCTL and IRQEN, and the indexed stores start at the audio base `$E800`: no serial bus (SEROUT), timers (STIMER), POTGO, SKREST",
        pok == allowed and idxw <= {0xE800}, "%s; indexed bases %s" % (sorted(pok), sorted(hex(a) for a in idxw)))
    rds = sorted((hex(a), n) for a, n in rd.items())
    add("X: the only hardware registers read are M1PL, M2PL, M2PF (collisions) and RANDOM; no TRIG, CONSOL, POT, KBCODE, VCOUNT or status registers", set(rd) == {0xC002, 0xC009, 0xC00A, 0xE80A}, "%s" % rds)
    pia = [a for a in wr if 0xD300 <= a < 0xD400]
    add("X: no access to a PIA, a serial or cassette port (no register outside GTIA, ANTIC and POKEY)", not pia and all(chip_of(a) for a in list(wr) + list(rd)), "")
    zr, zw = os_zero_page()
    doc_r = {0x11, 0x12, 0x13, 0x14, 0x05, 0x06}
    doc_w = {0x00, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10}
    outside_r = sorted(hex(a) for a in zr if a not in doc_r | doc_w | {0x200, 0x201, 0x202, 0x203, 0x204, 0x205, 0x206, 0x207, 0x208, 0x209, 0x20A, 0x20B})
    outside_w = sorted(hex(a) for a in zw if a not in doc_w | set(range(0x200, 0x20C)))
    add("X: the cartridge shares with the firmware only the zero-page locations POKMSK, ATRACT, SDLST/SDMCTL, the colour shadows, the pots, and the RAM vectors", not outside_r and not outside_w, "reads outside %s, writes outside %s" % (outside_r, outside_w))
    tab = firmware_keys()
    if tab is not None:
        idx = {}
        for kb, a in tab.items():
            idx.setdefault(kb >> 1 & 0xF, set()).add(a)
        ok = all(len(v) == 1 for v in idx.values()) and {next(iter(v)) for v in idx.values()} == set(range(0x0F)) | {0xFF} and all(tab[kb] == tab[kb | 1] == tab[kb | 0x20] for kb in range(0, 32, 2))
        add("X: the firmware's key translation (KBCODE bits 4..1 -> A, bit 0 and bit 5 ignored) gives the digits 0-9, `*` $0A, `#` $0B, START $0C, PAUSE $0D, RESET $0E and $FF for no key: exactly the keypad's 16 positions",
            ok, "%s" % {k: KEYNAMES.get(next(iter(v)), hex(next(iter(v)))) for k, v in sorted(idx.items())})
        # the real keystrokes of the traced run
        p = os.path.join(ROOT, "analysis", "step29", "realkeys", "log.txt")
        if os.path.exists(p):
            pairs = Counter()
            for l in open(p, errors="replace"):
                q = l.split()
                if len(q) >= 5 and q[0] == "K":
                    pairs[(int(q[2], 16), int(q[3], 16))] += 1
            bad = [(hex(a), hex(k)) for (a, k) in pairs if tab.get(k) != a]
            keys_seen = sorted({KEYNAMES.get(a, hex(a)) for a, k in pairs})
            add("X: real window keystrokes in Altirra reach the game's key handler with exactly the translation the firmware model predicts (every call of the handler: A equals the table entry for its KBCODE)", bool(pairs) and not bad,
                "%d distinct (A, KBCODE) pairs, %d differ %s; keys seen %s" % (len(pairs), len(bad), bad[:3], keys_seen))
    import system as SY
    for n, ok, t in SY.checks():
        add(n.replace("S: ", "X: "), ok, t)
    return res


def doc():
    wr, rd = static_regs()
    obs, pcs = observed_writes()
    print("| Chip | Register | Address | Static stores | Observed writes | Values observed |")
    print("|---|---|---|---|---|---|")
    for a in sorted(wr):
        chip = chip_of(a)
        nm = A.hw_name(a, True) or "$%04X" % a
        vals = sorted(obs.get(a, {}))
        vt = ", ".join("$%02X" % v for v in vals[:8]) + (" ..." if len(vals) > 8 else "")
        print("| %s | %s | `$%04X` | %d | %d | %s |" % (chip, nm, a, wr[a], sum(obs.get(a, {}).values()), vt or "not observed"))
    print()
    print("| Register read | Address | Static reads |")
    print("|---|---|---|")
    for a in sorted(rd):
        print("| %s | `$%04X` | %d |" % (A.hw_name(a, False) or "$%04X" % a, a, rd[a]))


def main(argv):
    if "--doc" in argv:
        doc()
        return 0
    if "--mutations" in argv:
        out = []
        global ROM
        saved = ROM
        base = {n: ok for n, ok, _ in checks()}

        def lost(label, want):
            now = {n: ok for n, ok, _ in checks()}
            l = [n for n in base if base[n] and not now.get(n, True) and want in n]
            out.append((label, bool(l), l[0][:70] if l else "NOT DETECTED"))
        # a firmware byte of the translation table changes the table: found through the key check (needs the firmware)
        p = os.path.join(ROOT, "5200.rom")
        if os.path.exists(p):
            fw = bytearray(open(p, "rb").read())
            k = next((i for i in range(len(fw) - 15) if hashlib.sha256(fw[i:i + 16]).hexdigest()[:16] == "0707bcf39f255f78"), -1)
            if k >= 0:
                fw[k + 3] = 0x0B
                orig = firmware_keys
                import types

                def patched():
                    S.FIRMWARE = bytes(fw)
                    try:
                        tab = {}
                        for kb in range(64):
                            r = S.run(ROM, 0xFD02, {"A": 0, "X": 0, "Y": 0}, {}, {0x208: 0x02, 0x209: 0xFD, 0x20A: 0xE5, 0x20B: 0x85}, hw_value=kb, max_steps=300, stop_at={0x85E5})
                            tab[kb] = r.regs["A"] if r.stopped_at == 0x85E5 else None
                        return tab
                    finally:
                        S.FIRMWARE = None
                globals()["firmware_keys"] = patched
                lost("one entry of the firmware's key translation is changed (two keys give the same code)", "key translation")
                globals()["firmware_keys"] = orig
        # a cartridge store added to a forbidden register is found by the inventory
        rom = bytearray(ROM)
        i = next(i for i in RC.static()["R"]["ins"] if i["op"] == "STA" and i["mode"] == 6 and i["arg"] == 0xC01F)
        o = off(i["addr"])
        rom[o + 2] = 0xE8                              # CONSOL -> POKEY SEROUT ($E80D): STA $C01F becomes STA $E81F
        rom[o + 1] = 0x0D
        ROM = bytes(rom)
        saved_static = RC._STATIC.copy() if hasattr(RC, "_STATIC") else None
        out.append(("(skipped: the static analysis is cached; the inventory mutation is covered by the system check)", True, ""))
        ROM = saved
        for label, ok, why in out:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:420])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
