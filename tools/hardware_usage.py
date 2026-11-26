#!/usr/bin/env python3
"""Stage 15/16: which parts of the machine does the reached code use?

Builds on tools/trace_opcodes.py (same reached-code set). For every reached instruction that has a
memory operand it classifies the address and reports usage per hardware register.

Register names come from cc65's Atari 5200 headers (_gtia.h, _pokey.h, _antic.h, _atari5200os.h): class B documentation.
Memory map used (cc65 atari5200.h / cfg): RAM $0000-$3FFF, cartridge $4000-$BFFF, GTIA $C000, ANTIC $D400, POKEY $E800, firmware $F800-$FFFF.

Usage: python -I tools/hardware_usage.py [rom]       Exit code 0 always (report tool).
Only reached code is covered (see docs/cpu-and-instruction-set.md for the limits).
"""
import os
import sys
from collections import defaultdict

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402

GTIA_W = ["HPOSP0", "HPOSP1", "HPOSP2", "HPOSP3", "HPOSM0", "HPOSM1", "HPOSM2", "HPOSM3", "SIZEP0", "SIZEP1", "SIZEP2", "SIZEP3",
          "SIZEM", "GRAFP0", "GRAFP1", "GRAFP2", "GRAFP3", "GRAFM", "COLPM0", "COLPM1", "COLPM2", "COLPM3", "COLPF0", "COLPF1",
          "COLPF2", "COLPF3", "COLBK", "PRIOR", "VDELAY", "GRACTL", "HITCLR", "CONSOL"]
GTIA_R = ["M0PF", "M1PF", "M2PF", "M3PF", "P0PF", "P1PF", "P2PF", "P3PF", "M0PL", "M1PL", "M2PL", "M3PL", "P0PL", "P1PL", "P2PL",
          "P3PL", "TRIG0", "TRIG1", "TRIG2", "TRIG3", "PAL", "u15", "u16", "u17", "u18", "u19", "u1A", "u1B", "u1C", "u1D", "u1E", "CONSOL"]
POKEY_W = ["AUDF1", "AUDC1", "AUDF2", "AUDC2", "AUDF3", "AUDC3", "AUDF4", "AUDC4", "AUDCTL", "STIMER", "SKREST", "POTGO", "u0C",
           "SEROUT", "IRQEN", "SKCTL"]
POKEY_R = ["POT0", "POT1", "POT2", "POT3", "POT4", "POT5", "POT6", "POT7", "ALLPOT", "KBCODE", "RANDOM", "u0B", "u0C", "SERIN",
           "IRQST", "SKSTAT"]
ANTIC_W = ["DMACTL", "CHACTL", "DLISTL", "DLISTH", "HSCROL", "VSCROL", "u06", "PMBASE", "u08", "CHBASE", "WSYNC", "VCOUNT(R)",
           "PENH(R)", "PENV(R)", "NMIEN", "NMIRES/NMIST"]
ANTIC_R = ["u00", "u01", "u02", "u03", "u04", "u05", "u06", "u07", "u08", "u09", "u0A", "VCOUNT", "PENH", "PENV", "u0E", "NMIST"]
OS_ZP = ["POKMSK", "RTCLOK", "RTCLOK+1", "CRITIC", "ATRACT", "SDLSTL", "SDLSTH", "SDMCTL", "PCOLR0", "PCOLR1", "PCOLR2", "PCOLR3",
         "COLOR0", "COLOR1", "COLOR2", "COLOR3", "COLOR4", "PADDL0", "PADDL1", "PADDL2", "PADDL3", "PADDL4", "PADDL5", "PADDL6", "PADDL7"]
OS_VEC = {0x200: "VINTER", 0x202: "VVBLKI", 0x204: "VVBLKD", 0x206: "VDSLST", 0x208: "VKEYBD", 0x20A: "VKEYPD", 0x20C: "VBRKKY",
          0x20E: "VBREAK", 0x210: "VSERIN", 0x212: "VSEROR", 0x214: "VSEROC", 0x216: "VTIMR1", 0x218: "VTIMR2", 0x21A: "VTIMR4"}

READ = {"LDA", "LDX", "LDY", "CMP", "CPX", "CPY", "BIT", "ADC", "SBC", "AND", "ORA", "EOR"}
WRITE = {"STA", "STX", "STY"}
RMW = {"INC", "DEC", "ASL", "LSR", "ROL", "ROR"}


def region(a):
    if a < 0x100:
        return "zero page"
    if a < 0x200:
        return "stack page"
    if a < 0x220:
        return "OS vectors $0200-$021F"
    if a < 0x4000:
        return "RAM $0220-$3FFF"
    if a < 0xC000:
        return "cartridge ROM"
    if a < 0xC100:
        return "GTIA"
    if 0xD400 <= a < 0xD500:
        return "ANTIC"
    if 0xE800 <= a < 0xE900:
        return "POKEY"
    if a >= 0xF800:
        return "firmware"
    return "other/unmapped"


def reg_name(reg, kind, a):
    low = a & 0x1F if reg == "GTIA" else a & 0x0F
    tbl = {"GTIA": (GTIA_R, GTIA_W), "POKEY": (POKEY_R, POKEY_W), "ANTIC": (ANTIC_R, ANTIC_W)}[reg]
    return (tbl[0] if kind == "R" else tbl[1])[low]


def main(path):
    rom = open(path, "rb").read()
    insns, problems, notes, seeds = T.full_trace(rom)
    acc = defaultdict(lambda: defaultdict(lambda: {"R": 0, "W": 0, "M": 0, "idx": 0, "sites": []}))
    ram_addrs, zp_addrs = set(), set()
    for off, (pc, op, ln) in insns.items():
        name, mode = T.OPS[op]
        if mode in (T.IMP, T.ACC, T.IMM, T.REL, T.IND) or name in ("JMP", "JSR") or ln == 1:
            continue
        if mode in (T.IZX, T.IZY):
            a = rom[off + 1]
            zp_addrs.add(a)
            continue
        a = int.from_bytes(rom[off + 1:off + ln], "little")
        idx = mode in (T.ZPX, T.ZPY, T.ABX, T.ABY)
        kind = "R" if name in READ else "W" if name in WRITE else "M" if name in RMW else None
        if kind is None:
            continue
        r = region(a)
        if r == "zero page":
            zp_addrs.add(a)
        if r == "RAM $0220-$3FFF":
            ram_addrs.add(a)
        if r in ("GTIA", "ANTIC", "POKEY"):
            key = reg_name(r, "W" if kind in ("W", "M") else "R", a) if True else ""
            if kind == "M":
                key = reg_name(r, "R", a)
            slot = acc[r][key]
            slot[kind] += 1
            if idx:
                slot["idx"] += 1
            slot["sites"].append(T.canon(off))
        elif r == "OS vectors $0200-$021F":
            slot = acc[r][OS_VEC.get(a & ~1, "$%04X" % a) + ("" if a % 2 == 0 else "+1")]
            slot[kind] += 1
            slot["sites"].append(T.canon(off))
        elif r == "zero page" and a < len(OS_ZP):
            slot = acc["zero page (console variables)"][OS_ZP[a]]
            slot[kind] += 1
    print("reached code: %d instructions (seeds %s)" % (len(insns), ", ".join("$%04X" % s for s in seeds)))
    for r in ("GTIA", "ANTIC", "POKEY", "OS vectors $0200-$021F", "zero page (console variables)"):
        if r not in acc:
            continue
        print("\n== %s: register usage (R=reads, W=writes, M=read-modify-write, idx=indexed) ==" % r)
        for k, s in sorted(acc[r].items(), key=lambda kv: (-(kv[1]["R"] + kv[1]["W"] + kv[1]["M"]), kv[0])):
            print("  %-14s R=%-3d W=%-3d M=%-2d idx=%-2d  e.g. %s" % (k, s["R"], s["W"], s["M"], s["idx"], ", ".join("$%04X" % x for x in s["sites"][:3])))
    print("\n== memory ==")
    print("zero-page addresses used (direct): %d distinct; %d of them in $00-$18 (console variables)" % (len(zp_addrs), len([a for a in zp_addrs if a < len(OS_ZP)])))
    if zp_addrs:
        print("  range $%02X-$%02X" % (min(zp_addrs), max(zp_addrs)))
    if ram_addrs:
        print("RAM $0220-$3FFF absolute addresses used: %d distinct, range $%04X-$%04X" % (len(ram_addrs), min(ram_addrs), max(ram_addrs)))
    print("accesses outside RAM/cartridge/GTIA/ANTIC/POKEY/firmware:", sorted({hex(int.from_bytes(rom[o + 1:o + insns[o][2]], 'little')) for o in insns
          if T.OPS[insns[o][1]][1] in (T.ABS, T.ABX, T.ABY) and T.OPS[insns[o][1]][0] not in ("JMP", "JSR")
          and region(int.from_bytes(rom[o + 1:o + insns[o][2]], 'little')) == "other/unmapped"}) or "none")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "Pac-Man.a52"))
