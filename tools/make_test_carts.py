#!/usr/bin/env python3
"""Stage 78, Step 51: tiny 5200 cartridges that put known pictures on Altirra's screen, to calibrate the video model.

  palette   every colour value 02, 04 ... FE as the background of one scan line (127 lines): the colour table of Altirra's GTIA

The programs are assembled here (a few opcodes; labels for the branches). Output: `analysis/step51/*.a52`, local (ADR-0001);
the layout copies the tail of the game's cartridge (16 KB at `$8000`, title, check bytes) with the start vector `$8000`.
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "analysis", "step51")

# 6502 opcodes used: (mnemonic, mode) -> opcode
OP = {("sei", "imp"): 0x78, ("cld", "imp"): 0xD8, ("ldx", "imm"): 0xA2, ("txs", "imp"): 0x9A, ("lda", "imm"): 0xA9,
      ("sta", "abs"): 0x8D, ("sta", "absx"): 0x9D, ("inx", "imp"): 0xE8, ("cpx", "imm"): 0xE0, ("bne", "rel"): 0xD0,
      ("stx", "abs"): 0x8E, ("jmp", "abs"): 0x4C, ("lda", "abs"): 0xAD, ("cmp", "imm"): 0xC9, ("ldy", "imm"): 0xA0,
      ("sty", "abs"): 0x8C, ("dex", "imp"): 0xCA, ("dey", "imp"): 0x88, ("nop", "imp"): 0xEA, ("lda", "absx"): 0xBD}
SIZES = {"imp": 1, "imm": 2, "rel": 2, "abs": 3, "absx": 3}


def assemble(lines, origin=0x8000):
    """Lines: 'label' | (mnemonic, operand) with operand an int (absolute), ('#', n) immediate, ('x', n) absolute,X or a label."""
    labels, pc, parsed = {}, origin, []
    for ln in lines:
        if isinstance(ln, str):
            labels[ln] = pc
            continue
        mn, arg = ln[0], ln[1] if len(ln) > 1 else None
        if arg is None:
            mode = "imp"
        elif isinstance(arg, tuple) and arg[0] == "#":
            mode = "imm"
        elif isinstance(arg, tuple) and arg[0] == "x":
            mode = "absx"
        elif mn == "bne":
            mode = "rel"
        else:
            mode = "abs"
        parsed.append((pc, mn, mode, arg))
        pc += SIZES[mode]
    out = bytearray()
    for pc, mn, mode, arg in parsed:
        out.append(OP[(mn, mode)])
        if mode == "imm":
            out.append(arg[1] & 255)
        elif mode == "rel":
            out.append((labels[arg] - (pc + 2)) & 255)
        elif mode in ("abs", "absx"):
            a = arg[1] if mode == "absx" else arg
            a = labels[a] if isinstance(a, str) else a
            out += bytes((a & 255, a >> 8))
    return bytes(out)


def header(program):
    """The tail of the game's own cartridge (title, check bytes) with the start vector of this program."""
    game = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
    rom = bytearray(b"\xff" * 0x4000)
    rom[0x2000:0x2000 + len(program)] = program  # the second chip is the one at $8000-$BFFF
    rom[0x3FD0:0x3FFE] = game[0x3FD0:0x3FFE]
    rom[0x3FFE:0x4000] = bytes((0x00, 0x80))
    return bytes(rom)


def setup():
    """Common start: interrupts off, DMA off, a display list of 30 blank-8 instructions and a jump at $0200, DMA on."""
    return [("sei",), ("cld",), ("ldx", ("#", 0xFF)), ("txs",),
            ("lda", ("#", 0)), ("sta", 0xD400), ("sta", 0xD40E), ("sta", 0xC01D), ("sta", 0xC01B), ("sta", 0xC01A),
            ("ldx", ("#", 0)), ("lda", ("#", 0x70)), "fill", ("sta", ("x", 0x0200)), ("inx",), ("cpx", ("#", 30)), ("bne", "fill"),
            ("lda", ("#", 0x41)), ("sta", 0x021E), ("lda", ("#", 0)), ("sta", 0x021F), ("lda", ("#", 2)), ("sta", 0x0220),
            ("lda", ("#", 0)), ("sta", 0xD402), ("lda", ("#", 2)), ("sta", 0xD403), ("lda", ("#", 0x22)), ("sta", 0xD400)]


def palette():
    prog = setup() + ["frame", ("lda", 0xD40B), ("cmp", ("#", 16)), ("bne", "frame"), ("ldx", ("#", 2)),
                      "bars", ("sta", 0xD40A), ("stx", 0xC01A), ("inx",), ("inx",), ("cpx", ("#", 0)), ("bne", "bars"),
                      ("sta", 0xD40A), ("stx", 0xC01A), ("jmp", "frame")]
    return header(assemble(prog))


def hscroll(n):
    """Rows of mode 4 with the horizontal scrolling bit and HSCROL = n: for ANTIC's DMA cycles (`dma_patterns.inc`)."""
    display_list = [0x70, 0x70, 0x70, 0x54, 0x00, 0x04, 0x54, 0x00, 0x04, 0x14, 0x04, 0x04, 0x04, 0x41, 0x00, 0x02]
    prog = [("sei",), ("cld",), ("ldx", ("#", 0xFF)), ("txs",), ("lda", ("#", 0)), ("sta", 0xD400), ("sta", 0xD40E), ("sta", 0xC01D),
            ("sta", 0xC01B), ("sta", 0xC01A)]
    for i, b in enumerate(display_list):
        prog += [("lda", ("#", b)), ("sta", 0x0200 + i)]
    prog += [("lda", ("#", 0)), ("sta", 0xD402), ("lda", ("#", 2)), ("sta", 0xD403), ("lda", ("#", n)), ("sta", 0xD404),
             ("lda", ("#", 0x20)), ("sta", 0xD407), ("lda", ("#", 0x30)), ("sta", 0xD409), ("lda", ("#", 0x3E)), ("sta", 0xD400),
             "spin", ("jmp", "spin")]
    return header(assemble(prog))


def main():
    os.makedirs(OUT, exist_ok=True)
    for n in range(16):
        open(os.path.join(OUT, "hscroll%d.a52" % n), "wb").write(hscroll(n))
    for name, fn in (("palette", palette),):
        open(os.path.join(OUT, name + ".a52"), "wb").write(fn())
        print(name, "written")


if __name__ == "__main__":
    sys.exit(main())
