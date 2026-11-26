#!/usr/bin/env python3
"""Register, flag and memory effects of the documented NMOS 6502 instructions (used by tools/calling.py and tools/sim6502.py checks).

effects(name, mode, arg) -> (uses, must_defs, may_defs)   sets of string tokens:
  registers 'A','X','Y'; flags 'C','Z','N','V';
  memory: 'z:XXXX' exact RAM location ($0000-$3FFF), 'a:XXXX' array based at XXXX (indexed access), 'p:XX' memory reached through the
  zero-page pointer at XX, 'h:XXXX' hardware register, 'r:XXXX' read-only table in the program window (ignored for parameters).
Exact stores are must-defs (kill); stores to arrays, pointers and hardware are may-defs. The stack and the S register are not modelled
(PHA/PLA/PHP/PLP use and define registers only). D and I flags are not tracked.
"""
BASE = 0x6000
FLAGS = ("C", "Z", "N", "V")


# mode numbers follow tools/trace_opcodes.py: IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL
IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, IND, IZX, IZY, REL = range(13)


def mem_token(mode, arg):
    """(token, exact, uses_from_addressing) for a memory operand."""
    if mode == ZP:
        return "z:%04X" % arg, True, set()
    if mode == ZPX:
        return "a:%04X" % arg, False, {"X"}
    if mode == ZPY:
        return "a:%04X" % arg, False, {"Y"}
    if mode == ABS:
        if arg < 0x4000:
            return "z:%04X" % arg, True, set()
        if arg >= 0xC000:
            return "h:%04X" % arg, False, set()
        return "r:%04X" % arg, False, set()
    if mode == ABX:
        return ("a:%04X" if arg < 0x4000 else "h:%04X" if arg >= 0xC000 else "r:%04X") % arg, False, {"X"}
    if mode == ABY:
        return ("a:%04X" if arg < 0x4000 else "h:%04X" if arg >= 0xC000 else "r:%04X") % arg, False, {"Y"}
    if mode == IZX:
        return "p:%02X" % ((arg) & 0xFF), False, {"X", "z:%04X" % (arg & 0xFF), "z:%04X" % ((arg + 1) & 0xFF)}
    if mode == IZY:
        return "p:%02X" % arg, False, {"Y", "z:%04X" % arg, "z:%04X" % ((arg + 1) & 0xFF)}
    return None, False, set()


def effects(name, mode, arg):
    uses, must, may = set(), set(), set()
    tok, exact, addr_uses = mem_token(mode, arg) if mode in (ZP, ZPX, ZPY, ABS, ABX, ABY, IZX, IZY) else (None, False, set())
    uses |= addr_uses

    def read_mem():
        if tok is not None and not tok.startswith("r:"):
            uses.add(tok)

    def write_mem():
        if tok is None:
            return
        if tok.startswith("r:"):
            return
        (must if exact else may).add(tok)

    nz = {"N", "Z"}
    if name == "LDA":
        read_mem(); must.update({"A"} | nz)
    elif name == "LDX":
        read_mem(); must.update({"X"} | nz)
    elif name == "LDY":
        read_mem(); must.update({"Y"} | nz)
    elif name == "STA":
        uses.add("A"); write_mem()
    elif name == "STX":
        uses.add("X"); write_mem()
    elif name == "STY":
        uses.add("Y"); write_mem()
    elif name in ("TAX", "TAY"):
        uses.add("A"); must.update({"X" if name == "TAX" else "Y"} | nz)
    elif name in ("TXA", "TYA"):
        uses.add("X" if name == "TXA" else "Y"); must.update({"A"} | nz)
    elif name == "TSX":
        must.update({"X"} | nz)
    elif name == "TXS":
        uses.add("X")
    elif name in ("INX", "DEX"):
        uses.add("X"); must.update({"X"} | nz)
    elif name in ("INY", "DEY"):
        uses.add("Y"); must.update({"Y"} | nz)
    elif name in ("INC", "DEC"):
        read_mem(); write_mem(); must.update(nz)
        if tok is not None and not exact:
            may.add(tok)
    elif name in ("ADC", "SBC"):
        uses.update({"A", "C"}); read_mem(); must.update({"A", "C", "V"} | nz)
    elif name in ("AND", "ORA", "EOR"):
        uses.add("A"); read_mem(); must.update({"A"} | nz)
    elif name == "CMP":
        uses.add("A"); read_mem(); must.update({"C"} | nz)
    elif name == "CPX":
        uses.add("X"); read_mem(); must.update({"C"} | nz)
    elif name == "CPY":
        uses.add("Y"); read_mem(); must.update({"C"} | nz)
    elif name == "BIT":
        uses.add("A"); read_mem(); must.update({"V"} | nz)
    elif name in ("ASL", "LSR", "ROL", "ROR"):
        if name in ("ROL", "ROR"):
            uses.add("C")
        if mode == ACC:
            uses.add("A"); must.add("A")
        else:
            read_mem(); write_mem()
        must.update({"C"} | nz)
    elif name == "BCC" or name == "BCS":
        uses.add("C")
    elif name in ("BEQ", "BNE"):
        uses.add("Z")
    elif name in ("BMI", "BPL"):
        uses.add("N")
    elif name in ("BVC", "BVS"):
        uses.add("V")
    elif name == "PHA":
        uses.add("A")
    elif name == "PLA":
        must.update({"A"} | nz)
    elif name == "PHP":
        uses.update(FLAGS)
    elif name == "PLP":
        must.update(FLAGS)
    elif name in ("CLC", "SEC"):
        must.add("C")
    elif name == "CLV":
        must.add("V")
    # CLD, SED, CLI, SEI, NOP, BRK, JMP, JSR, RTS, RTI: no register/flag/memory effect modelled
    return uses, must, may


REGS = ("A", "X", "Y")
ALL_RF = set(REGS) | set(FLAGS)
