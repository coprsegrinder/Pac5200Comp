#!/usr/bin/env python3
"""A small NMOS 6502 simulator for testing individual functions of the reconstructed program (documented opcodes, binary and decimal ADC/SBC).

Purpose: dependency tests. A function is started with chosen registers, flags and RAM and runs until the RTS that matches its entry;
the final registers, flags and RAM writes are returned. It does not model timing, interrupts or the hardware chips (reads of
$C000-$FFFF return a value given by the caller; writes are recorded and otherwise ignored).
Program ROM is the 16 KB image at $6000-$9FFF (file offset + $6000), also visible at the alias addresses $4000-$5FFF / $A000-$BFFF.
"""
import os
import sys

sys.dont_write_bytecode = True
FIRMWARE = None      # optional 2 KB firmware image at $F800 (set by tools that replay firmware code; never stored in the repository)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402


class Result:
    def __init__(self):
        self.regs = {}
        self.writes = {}     # address -> final value (RAM below $4000 except the stack page)
        self.reads_first = []  # RAM addresses read before being written, in order (excluding the stack page)
        self.hw_access = False
        self.steps = 0
        self.ok = True
        self.stopped_at = None
        self.indirect = []    # (zero-page pointer, effective address, base address of the pointer value) for every (zp),Y / (zp,X) access
        self.indexed = []     # (pc, base address, index value) for every zp,X / zp,Y / abs,X / abs,Y access
        self.hw_writes = []   # (address, value) of every store to a hardware register ($C000 and above), in order
        self.max_stack = 0    # deepest stack use in bytes below the starting stack pointer


def run(rom, entry, regs, flags, ram, hw_value=0, max_steps=4000, stop_at=None, hw_map=None):
    """Run the function at `entry` (program address). regs: dict A,X,Y; flags: dict C,Z,N,V,D; ram: dict addr->value (default 0)."""
    mem = dict(ram)
    A, X, Y = regs["A"], regs["X"], regs["Y"]
    C, Z, N, V, D = (flags.get(k, 0) for k in "CZNVD")
    sp = 0xF0
    written, res = set(), Result()

    def rd(addr):
        addr &= 0xFFFF
        if addr >= 0xC000 and addr < 0xF800:
            res.hw_access = True
            return hw_map.get(addr, hw_value) if hw_map else hw_value
        if FIRMWARE is not None and addr >= 0xF800:
            return FIRMWARE[addr - 0xF800]
        if addr >= 0x4000 and addr < 0xC000:
            return rom[(addr - 0x6000) % 0x4000 if addr >= 0x6000 and addr < 0xA000 else (addr - 0x4000) % 0x2000 + (0 if addr < 0x6000 else 0x2000)]
        if addr < 0x4000:
            if not (0x100 <= addr < 0x200) and addr not in written:
                res.reads_first.append(addr)
            return mem.get(addr, 0)
        return 0

    def wr(addr, v):
        addr &= 0xFFFF
        v &= 0xFF
        if addr < 0x4000:
            mem[addr] = v
            if not (0x100 <= addr < 0x200):
                written.add(addr)
                res.writes[addr] = v
        elif addr >= 0xC000:
            res.hw_access = True
            res.hw_writes.append((addr, v))

    def push(v):
        nonlocal sp
        mem[0x100 + sp] = v & 0xFF
        sp = (sp - 1) & 0xFF
        res.max_stack = max(res.max_stack, 0xF0 - sp)

    def pull():
        nonlocal sp
        sp = (sp + 1) & 0xFF
        return mem.get(0x100 + sp, 0)

    def setnz(v):
        nonlocal N, Z
        Z = 1 if (v & 0xFF) == 0 else 0
        N = 1 if v & 0x80 else 0

    def adc(v):
        nonlocal A, C, Z, N, V
        if D:
            lo = (A & 0xF) + (v & 0xF) + C
            hi = (A >> 4) + (v >> 4)
            tmp = A + v + C
            Z = 1 if (tmp & 0xFF) == 0 else 0
            if lo > 9:
                lo += 6
                hi += 1 if lo > 0xF else 0
                lo &= 0xF
            else:
                lo &= 0xF
            N = 1 if (hi & 8) else 0
            V = 1 if (~(A ^ v) & (A ^ (hi << 4)) & 0x80) else 0
            if hi > 9:
                hi += 6
            C = 1 if hi > 0xF else 0
            A = ((hi & 0xF) << 4) | lo
        else:
            t = A + v + C
            V = 1 if (~(A ^ v) & (A ^ t) & 0x80) else 0
            C = 1 if t > 0xFF else 0
            A = t & 0xFF
            setnz(A)

    def sbc(v):
        nonlocal A, C, Z, N, V
        if D:
            t = A - v - (1 - C)
            lo = (A & 0xF) - (v & 0xF) - (1 - C)
            hi = (A >> 4) - (v >> 4)
            if lo < 0:
                lo -= 6
                hi -= 1
            if hi < 0:
                hi -= 6
            V = 1 if ((A ^ v) & (A ^ (t & 0xFF)) & 0x80) else 0
            C = 1 if t >= 0 else 0
            setnz(t & 0xFF)
            A = ((hi & 0xF) << 4) | (lo & 0xF)
        else:
            t = A - v - (1 - C)
            V = 1 if ((A ^ v) & (A ^ t) & 0x80) else 0
            C = 1 if t >= 0 else 0
            A = t & 0xFF
            setnz(A)

    pc = entry
    depth = 0
    while res.steps < max_steps:
        if stop_at is not None and (pc == stop_at if isinstance(stop_at, int) else pc in stop_at):
            res.stopped_at = pc
            break
        res.steps += 1
        op = rd(pc)
        if op not in T.OPS:
            res.ok = False
            break
        name, mode = T.OPS[op]
        ln = T.LEN[mode]
        b1 = rd(pc + 1) if ln > 1 else 0
        b2 = rd(pc + 2) if ln > 2 else 0
        arg16 = b1 | (b2 << 8)
        nxt = (pc + ln) & 0xFFFF
        # effective address
        ea = None
        if mode == T.ZP:
            ea = b1
        elif mode == T.ZPX:
            ea = (b1 + X) & 0xFF
        elif mode == T.ZPY:
            ea = (b1 + Y) & 0xFF
        elif mode == T.ABS:
            ea = arg16
        elif mode == T.ABX:
            ea = (arg16 + X) & 0xFFFF
        elif mode == T.ABY:
            ea = (arg16 + Y) & 0xFFFF
        if mode in (T.ZPX, T.ABX):
            res.indexed.append((pc, arg16 if mode == T.ABX else b1, X))
        elif mode in (T.ZPY, T.ABY):
            res.indexed.append((pc, arg16 if mode == T.ABY else b1, Y))
        elif mode == T.IZX:
            p = (b1 + X) & 0xFF
            ea = rd(p) | (rd((p + 1) & 0xFF) << 8)
            res.indirect.append((p, ea, ea))
        elif mode == T.IZY:
            base = rd(b1) | (rd((b1 + 1) & 0xFF) << 8)
            ea = (base + Y) & 0xFFFF
            res.indirect.append((b1, ea, base))
        val = None
        if mode == T.IMM:
            val = b1

        def operand():
            return val if val is not None else rd(ea)

        if name == "LDA":
            A = operand(); setnz(A)
        elif name == "LDX":
            X = operand(); setnz(X)
        elif name == "LDY":
            Y = operand(); setnz(Y)
        elif name == "STA":
            wr(ea, A)
        elif name == "STX":
            wr(ea, X)
        elif name == "STY":
            wr(ea, Y)
        elif name == "TAX":
            X = A; setnz(X)
        elif name == "TAY":
            Y = A; setnz(Y)
        elif name == "TXA":
            A = X; setnz(A)
        elif name == "TYA":
            A = Y; setnz(A)
        elif name == "TSX":
            X = sp; setnz(X)
        elif name == "TXS":
            sp = X
        elif name == "INX":
            X = (X + 1) & 0xFF; setnz(X)
        elif name == "INY":
            Y = (Y + 1) & 0xFF; setnz(Y)
        elif name == "DEX":
            X = (X - 1) & 0xFF; setnz(X)
        elif name == "DEY":
            Y = (Y - 1) & 0xFF; setnz(Y)
        elif name == "INC":
            v = (rd(ea) + 1) & 0xFF; wr(ea, v); setnz(v)
        elif name == "DEC":
            v = (rd(ea) - 1) & 0xFF; wr(ea, v); setnz(v)
        elif name == "ADC":
            adc(operand())
        elif name == "SBC":
            sbc(operand())
        elif name == "AND":
            A &= operand(); setnz(A)
        elif name == "ORA":
            A |= operand(); setnz(A)
        elif name == "EOR":
            A ^= operand(); setnz(A)
        elif name in ("CMP", "CPX", "CPY"):
            r = {"CMP": A, "CPX": X, "CPY": Y}[name]
            v = operand()
            C = 1 if r >= v else 0
            setnz((r - v) & 0xFF)
        elif name == "BIT":
            v = rd(ea)
            Z = 1 if (A & v) == 0 else 0
            N = 1 if v & 0x80 else 0
            V = 1 if v & 0x40 else 0
        elif name in ("ASL", "LSR", "ROL", "ROR"):
            v = A if mode == T.ACC else rd(ea)
            if name == "ASL":
                c = v >> 7; v = (v << 1) & 0xFF
            elif name == "LSR":
                c = v & 1; v >>= 1
            elif name == "ROL":
                c = v >> 7; v = ((v << 1) | C) & 0xFF
            else:
                c = v & 1; v = (v >> 1) | (C << 7)
            C = c
            setnz(v)
            if mode == T.ACC:
                A = v
            else:
                wr(ea, v)
        elif name == "PHA":
            push(A)
        elif name == "PLA":
            A = pull(); setnz(A)
        elif name == "PHP":
            push(C | (Z << 1) | (D << 3) | 0x30 | (V << 6) | (N << 7))
        elif name == "PLP":
            p = pull(); C, Z, D, V, N = p & 1, (p >> 1) & 1, (p >> 3) & 1, (p >> 6) & 1, (p >> 7) & 1
        elif name == "CLC":
            C = 0
        elif name == "SEC":
            C = 1
        elif name == "CLV":
            V = 0
        elif name == "CLD":
            D = 0
        elif name == "SED":
            D = 1
        elif name in ("CLI", "SEI", "NOP"):
            pass
        elif name == "BRK":
            res.ok = False
            break
        elif mode == T.REL:
            cond = {"BCC": not C, "BCS": C, "BEQ": Z, "BNE": not Z, "BMI": N, "BPL": not N, "BVC": not V, "BVS": V}[name]
            if cond:
                nxt = (nxt + (b1 - 256 if b1 >= 128 else b1)) & 0xFFFF
        elif name == "JMP":
            nxt = arg16 if mode == T.ABS else (rd(arg16) | (rd((arg16 & 0xFF00) | ((arg16 + 1) & 0xFF)) << 8))
        elif name == "JSR":
            push(((pc + 2) >> 8) & 0xFF); push((pc + 2) & 0xFF)
            depth += 1
            nxt = arg16
        elif name == "RTS":
            if depth == 0:
                break
            lo = pull(); hi = pull()
            nxt = ((hi << 8) | lo) + 1
            depth -= 1
        elif name == "RTI":
            res.ok = False
            break
        pc = nxt
    else:
        res.ok = False
    res.regs = {"A": A, "X": X, "Y": Y, "C": C, "Z": Z, "N": N, "V": V}
    res.ram = mem
    return res
