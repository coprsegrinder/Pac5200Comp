#!/usr/bin/env python3
"""Stages 26-27: generate the initial ca65 disassembly of the ROM from the region database.

Output (local, derived material; the default folder src/reconstruction/ is git-ignored, ADR-0001):
  pacman.s    ca65 source: one 16 KB segment at the PROGRAM'S OWN addresses $6000-$9FFF (file offset + $6000), code as instructions,
              data as .byte/.res
  pacman.cfg  ld65 configuration: one 16 KB memory area written into the 16 KB file

Rules (so that the reassembled file is byte-identical to the ROM):
  * code regions of the database are decoded instruction by instruction; everything else is data;
  * absolute-mode instructions with a zero-page operand are written with the `a:` prefix (force absolute);
  * operands that point into the program's address window $6000-$9FFF become labels (`L7200`); the program never uses the hardware
    aliases $4000-$5FFF and $A000-$BFFF (F-097), but if an operand did, it would be written `L7200-$2000` / `L8000+$2000` so the bytes
    stay as they are; targets inside an instruction fall back to numeric operands;
  * labels are named after their program address (inferred names come later, Stage 30). Documents written before Step 17 give chip A
    addresses as $4000-$5FFF (the lowest alias): add $2000 to get the program address.

Usage: python -I tools/gen_disasm.py [rom] [--out src/reconstruction]     Exit code 0.
"""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_regions as B  # noqa: E402
import trace_opcodes as T  # noqa: E402

CFG = """# ld65 configuration for the Pac-Man (Atari 5200) reconstruction: the 16 KB image as the program sees it, linear at $6000-$9FFF.
MEMORY {
    ROM: file = %O, start = $6000, size = $4000, fill = yes, fillval = $FF;
}
SEGMENTS {
    ROM: load = ROM, type = ro;
}
"""

BASE = 0x6000  # program address of file offset 0

READ_ADDR_MODES = (T.ABS, T.ABX, T.ABY)


def program_address(addr):
    """Map an address in cartridge space to the program's window: (program address, alias offset) or (None, 0).
    Alias offset is addr - program address (0 inside $6000-$9FFF, -$2000 for $4000-$5FFF, +$2000 for $A000-$BFFF)."""
    if BASE <= addr < BASE + 0x4000:
        return addr, 0
    if 0x4000 <= addr < BASE:
        return addr + 0x2000, -0x2000
    if BASE + 0x4000 <= addr < 0xC000:
        return addr - 0x2000, 0x2000
    return None, 0


def operand_text(mode, name, arg, pc, sym):
    h2 = "$%02X" % (arg & 0xFF)
    if mode == T.IMP:
        return ""
    if mode == T.ACC:
        return "a"
    if mode == T.IMM:
        return "#" + h2
    if mode == T.ZP:
        return h2
    if mode == T.ZPX:
        return h2 + ",x"
    if mode == T.ZPY:
        return h2 + ",y"
    if mode == T.IZX:
        return "(%s,x)" % h2
    if mode == T.IZY:
        return "(%s),y" % h2
    if mode == T.REL:
        tgt = (pc + 2 + (arg - 256 if arg >= 128 else arg)) & 0xFFFF
        return sym(tgt, False)
    # absolute family
    text = sym(arg, name in ("JMP", "JSR"))
    if mode == T.IND:
        return "(%s)" % text
    suffix = ",x" if mode == T.ABX else ",y" if mode == T.ABY else ""
    if arg < 0x100 and name not in ("JMP", "JSR") and mode in READ_ADDR_MODES:
        return "a:" + text + suffix
    return text + suffix


def generate(rom):
    db, insns = B.build(rom)
    regions = db["regions"]
    # ---- decode code regions
    decoded = {}  # file offset -> (length, opcode)
    inst_start = set()
    for r in regions:
        if r["class"] != "code":
            continue
        o = r["start"]
        while o <= r["end"]:
            op = rom[o]
            if op not in T.OPS:
                raise SystemExit("illegal opcode inside a code region at 0x%04X" % o)
            ln = T.LEN[T.OPS[op][1]]
            decoded[o] = (ln, op)
            inst_start.add(o)
            o += ln
        if o != r["end"] + 1:
            raise SystemExit("instruction crosses the end of code region 0x%04X" % r["start"])
    code_bytes = set()
    for o, (ln, _) in decoded.items():
        code_bytes.update(range(o, o + ln))

    # ---- which program addresses become labels
    wanted = set()

    def note(addr):
        c, _ = program_address(addr)
        if c is not None:
            wanted.add(c)

    for o, (ln, op) in decoded.items():
        name, mode = T.OPS[op]
        arg = int.from_bytes(rom[o + 1:o + ln], "little") if ln > 1 else 0
        pc = BASE + o
        if mode == T.REL:
            note((pc + 2 + (arg - 256 if arg >= 128 else arg)) & 0xFFFF)
        elif mode in (T.ABS, T.ABX, T.ABY):
            note(arg)

    def label_ok(c):
        o = c - BASE
        return 0 <= o < len(rom) and (o in inst_start or o not in code_bytes)

    labels = {c for c in wanted if label_ok(c)}
    skipped = sorted(c for c in wanted if not label_ok(c))

    def sym(addr, is_jump):
        c, alias = program_address(addr)
        if c is not None and c in labels:
            return "L%04X%s" % (c, "" if alias == 0 else ("+$%04X" % alias if alias > 0 else "-$%04X" % -alias))
        return "$%04X" % addr

    # ---- emit
    lines = [
        "; Pac-Man (Atari 5200) - initial disassembly generated by tools/gen_disasm.py",
        "; DERIVED MATERIAL: do not commit (ADR-0001). Labels are named after their program address; no inferred names yet.",
        "; The program sees the 16 KB image linearly at $6000-$9FFF (file offset + $6000). The hardware also shows it at $4000-$5FFF",
        "; (first 8 KB) and $A000-$BFFF (last 8 KB); documents written before Step 17 use the $4000-$5FFF alias for the first 8 KB.",
        '.setcpu "6502"',
        '.segment "ROM"',
        "",
    ]
    nlab = 0
    for r in regions:
        doc = "" if r["end"] >= 0x2000 and r["start"] >= 0x2000 else "  (docs: $%04X-$%04X)" % (r["cpu_start"], r["cpu_end"])
        lines.append("; ---- %s  file 0x%04X-0x%04X  $%04X-$%04X%s  %d bytes  [%s]" % (r["class"], r["start"], r["end"], BASE + r["start"], BASE + r["end"], doc, r["length"], r["status"]))
        lines.append("; %s" % r["evidence"])
        o, end = r["start"], r["end"]
        if r["class"] == "code":
            while o <= end:
                ln, op = decoded[o]
                name, mode = T.OPS[op]
                arg = int.from_bytes(rom[o + 1:o + ln], "little") if ln > 1 else 0
                pc = BASE + o
                if pc in labels:
                    lines.append("L%04X:" % pc)
                    nlab += 1
                ops = operand_text(mode, name, arg, pc, sym)
                lines.append("        %-4s %-24s; $%04X" % (name.lower(), ops, pc))
                o += ln
        else:
            fill = r["class"] in ("fill_zero", "fill_ff", "unused_ff")
            while o <= end:
                pc = BASE + o
                if pc in labels:
                    lines.append("L%04X:" % pc)
                    nlab += 1
                nxt = end + 1
                for k in range(o + 1, end + 1):
                    if BASE + k in labels:
                        nxt = k
                        break
                if fill:
                    lines.append("        .res %d, $%02X" % (nxt - o, rom[o]))
                else:
                    for q in range(o, nxt, 16):
                        chunk = rom[q:min(q + 16, nxt)]
                        lines.append("        .byte %s" % ",".join("$%02X" % b for b in chunk))
                o = nxt
        lines.append("")
    stats = {"regions": len(regions), "instructions": len(decoded), "labels": nlab, "label_targets_skipped": skipped,
             "lines": len(lines)}
    return "\n".join(lines) + "\n", CFG, stats


def main(argv):
    path, out = "Pac-Man.a52", os.path.join("src", "reconstruction")
    i = 0
    while i < len(argv):
        if argv[i] == "--out":
            out = argv[i + 1]
            i += 1
        else:
            path = argv[i]
        i += 1
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    src, cfg, stats = generate(rom)
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "pacman.s"), "w", newline="\n").write(src)
    open(os.path.join(out, "pacman.cfg"), "w", newline="\n").write(cfg)
    print("wrote %s/pacman.s and pacman.cfg: %d regions, %d instructions, %d labels, %d source lines" % (out, stats["regions"], stats["instructions"], stats["labels"], stats["lines"]))
    print("label targets that fall inside an instruction (written numerically):", ["$%04X" % c for c in stats["label_targets_skipped"]] or "none")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
