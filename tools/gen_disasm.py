#!/usr/bin/env python3
"""Stages 26-27 and 30: generate the annotated ca65 disassembly of the ROM from the region database.

Output (local, derived material; the default folder src/reconstruction/ is git-ignored, ADR-0001):
  pacman.s    ca65 source: one 16 KB segment at the PROGRAM'S OWN addresses $6000-$9FFF (file offset + $6000)
  pacman.cfg  ld65 configuration: one 16 KB memory area written into the 16 KB file

Rules (so that the reassembled file is byte-identical to the ROM; checked by tools/build_reconstruction.py):
  * code regions of the database are decoded instruction by instruction; everything else is data;
  * absolute-mode instructions with a zero-page operand are written with the `a:` prefix (force absolute);
  * operands that point into the program's address window $6000-$9FFF become labels; operands in RAM or in the hardware register
    ranges are written with the names of tools/annotations.py (all INFERRED, none original) or numerically when no name is known;
  * aliases ($4000-$5FFF, $A000-$BFFF) would be written `L7200-$2000` / `+$2000` (none exist, F-097);
  * data regions are written in the form that matches their structure (.word for pointer tables, display-list entries with
    comments, strings with their text, sound records by four) without changing a single byte.

Usage: python -I tools/gen_disasm.py [rom] [--out src/reconstruction]     Exit code 0.
"""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import build_regions as B  # noqa: E402
import calling as K  # noqa: E402
import memory_map as M  # noqa: E402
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
WRITES = {"STA", "STX", "STY", "INC", "DEC", "ASL", "LSR", "ROL", "ROR"}
REG_MODIFIERS = {"A": {"LDA", "TXA", "TYA", "PLA", "ADC", "SBC", "AND", "ORA", "EOR", "JSR"},
                 "X": {"LDX", "TAX", "TSX", "INX", "DEX", "JSR"}, "Y": {"LDY", "TAY", "INY", "DEY", "JSR"}}


def program_address(addr):
    """(program address, alias offset) for an address in cartridge space, else (None, 0)."""
    if BASE <= addr < BASE + 0x4000:
        return addr, 0
    if 0x4000 <= addr < BASE:
        return addr + 0x2000, -0x2000
    if BASE + 0x4000 <= addr < 0xC000:
        return addr - 0x2000, 0x2000
    return None, 0


def generate(rom):
    db, insns = B.build(rom)
    regions = db["regions"]
    # ---- decode code regions
    sigs = K.analyse(rom)[7]  # static signatures of the functions (docs/calling.md)
    decoded, inst_start = {}, set()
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

    # ---- names
    names = {}  # program address -> (name, comment)
    for a, (n, c) in A.CODE_NAMES.items():
        names[a] = (n, c)
    for a, (n, c) in A.DATA_NAMES.items():
        names[a] = (n, c)
    used_names = {n for n, _ in names.values()}
    for r in regions:
        if r["class"] == "string":
            a = BASE + r["start"]
            n = A.string_name(rom[r["start"]:r["end"] + 1])
            if n and a not in names:
                if n in used_names:
                    n = "%s_%04X" % (n, a)
                used_names.add(n)
                text = "".join(A.screen_char(b) for b in rom[r["start"]:r["end"] + 1])
                names[a] = (n, 'Screen-code text "%s" (%d bytes).' % (text.strip(), r["length"]))

    # ---- which program addresses become labels
    wanted = set(names)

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
    for r in regions:  # pointer tables refer to cartridge addresses too
        if r["class"] == "pointer_table":
            for k in range(r["start"], r["end"] + 1, 2):
                note(rom[k] | rom[k + 1] << 8)

    def label_ok(c):
        o = c - BASE
        return 0 <= o < len(rom) and (o in inst_start or o not in code_bytes)

    labels = {c for c in wanted if label_ok(c)}
    skipped = sorted(c for c in wanted if not label_ok(c))
    bad_names = sorted(c for c in names if not label_ok(c))
    if bad_names:
        raise SystemExit("named addresses that fall inside an instruction: %s" % ["$%04X" % c for c in bad_names])
    vec_cands = {}
    for vec, addr in T.auto_seeds(rom, insns, with_vectors=True):
        vec_cands.setdefault(vec, []).append(addr)
    last_lo = {}
    counts = {"zp_named": 0, "zp_numeric": 0, "abs_ram_named": 0, "abs_ram_numeric": 0, "hw_named": 0, "hw_numeric": 0, "vector_immediates": 0}

    def lname(c):
        return names[c][0] if c in names else "L%04X" % c

    def cart_sym(addr):
        c, alias = program_address(addr)
        if c is not None and c in labels:
            return "%s%s" % (lname(c), "" if alias == 0 else ("+$%04X" % alias if alias > 0 else "-$%04X" % -alias))
        return "$%04X" % addr

    def operand(name, mode, arg, pc):
        h2 = "$%02X" % (arg & 0xFF)
        if mode == T.IMP:
            return ""
        if mode == T.ACC:
            return "a"
        if mode == T.IMM:
            return "#" + h2
        if mode in (T.ZP, T.ZPX, T.ZPY, T.IZX, T.IZY):
            s = A.ram_name(arg) or h2
            counts["zp_named" if A.ram_name(arg) else "zp_numeric"] += 1
            return {T.ZP: s, T.ZPX: s + ",x", T.ZPY: s + ",y", T.IZX: "(%s,x)" % s, T.IZY: "(%s),y" % s}[mode]
        if mode == T.REL:
            return cart_sym((pc + 2 + (arg - 256 if arg >= 128 else arg)) & 0xFFFF)
        # absolute family
        if program_address(arg)[0] is not None:
            text = cart_sym(arg)
        elif arg >= 0xC000 and (A.hw_name(arg, name in WRITES) is not None):
            text = A.hw_name(arg, name in WRITES)
            counts["hw_named"] += 1
        elif arg < 0x4000 and A.ram_name(arg):
            text = A.ram_name(arg)
            counts["abs_ram_named"] += 1
        else:
            text = "$%04X" % arg
            counts["hw_numeric" if arg >= 0xC000 else "abs_ram_numeric"] += 1
        if mode == T.IND:
            return "(%s)" % text
        suffix = ",x" if mode == T.ABX else ",y" if mode == T.ABY else ""
        if arg < 0x100 and name not in ("JMP", "JSR") and mode in READ_ADDR_MODES:
            return "a:" + text + suffix
        return text + suffix

    def imm_operand(o, name, arg):
        """`#<Handler` / `#>Handler` for the immediates that install a handler address into a RAM vector."""
        ln = decoded[o][0]
        nxt = decoded.get(o + ln)
        if not nxt:
            return "#$%02X" % arg
        nname, nmode = T.OPS[nxt[1]]
        if nname != "ST" + name[2] or nmode not in (T.ZP, T.ABS):
            return "#$%02X" % arg
        a = int.from_bytes(rom[o + ln + 1:o + ln + nxt[0]], "little")
        base = a if a in A.OS_VECTORS else a - 1 if (a - 1) in A.OS_VECTORS else None
        if base is None:
            return "#$%02X" % arg
        if a == base:
            c = [x for x in vec_cands.get(base, []) if x & 0xFF == arg and x in labels and x in names]
            if len(c) == 1:
                last_lo[base] = c[0]
                counts["vector_immediates"] += 1
                return "#<" + lname(c[0])
        else:
            x = last_lo.get(base)
            if x is not None and (x >> 8) == arg:
                counts["vector_immediates"] += 1
                return "#>" + lname(x)
        return "#$%02X" % arg

    def target_register(mode, arg):
        """Register/variable name a store writes to (for comments), or None."""
        if mode in (T.ABS, T.ABX, T.ABY) and arg >= 0xC000:
            return A.hw_name(arg, True)
        if mode == T.ZP and arg in A.OS_ZP:
            return A.OS_ZP[arg][0]
        return None

    # ---- emit
    lines = [
        "; Pac-Man (Atari 5200) - annotated disassembly generated by tools/gen_disasm.py",
        "; DERIVED MATERIAL: do not commit (ADR-0001). ALL NAMES ARE INFERRED by analysis (docs/symbols.md); none is original.",
        "; The program sees the 16 KB image linearly at $6000-$9FFF (file offset + $6000). The hardware also shows it at $4000-$5FFF",
        "; (first 8 KB) and $A000-$BFFF (last 8 KB); documents written before Step 17 use the $4000-$5FFF alias for the first 8 KB.",
        '.setcpu "6502"',
        "",
    ] + A.all_equates() + ['.segment "ROM"', ""]
    nlab = 0
    named_used = 0
    ncomments = 0
    for r in regions:
        doc = "" if r["start"] >= 0x2000 else "  (docs: $%04X-$%04X)" % (r["cpu_start"], r["cpu_end"])
        lines.append("; ---- %s  file 0x%04X-0x%04X  $%04X-$%04X%s  %d bytes  [%s]" % (r["class"], r["start"], r["end"], BASE + r["start"], BASE + r["end"], doc, r["length"], r["status"]))
        lines.append("; %s" % r["evidence"])
        o, end = r["start"], r["end"]
        if r["class"] == "code":
            hist = []  # (mnemonic, mode, arg, had_label) of the previous instructions in this region
            while o <= end:
                ln, op = decoded[o]
                name, mode = T.OPS[op]
                arg = int.from_bytes(rom[o + 1:o + ln], "little") if ln > 1 else 0
                pc = BASE + o
                had_label = pc in labels
                if had_label:
                    if pc in names:
                        lines.append("; %s" % names[pc][1])
                        named_used += 1
                    if pc in sigs:
                        lines.append("; signature (static analysis, docs/calling.md): %s" % K.signature_line(sigs[pc]))
                    lines.append("%s:" % lname(pc))
                    nlab += 1
                ops = imm_operand(o, name, arg) if (mode == T.IMM and name in ("LDA", "LDX", "LDY")) else operand(name, mode, arg, pc)
                comment = "$%04X" % pc
                if name in ("STA", "STX", "STY") and not had_label:
                    treg = target_register(mode, arg)
                    src = {"STA": "A", "STX": "X", "STY": "Y"}[name]
                    if treg:
                        for back in range(len(hist) - 1, max(len(hist) - 4, -1), -1):
                            hn, hm, ha, hl = hist[back]
                            if hn == "LD" + src and hm == T.IMM:
                                between = hist[back + 1:]
                                if not any(b[0] in REG_MODIFIERS[src] or b[3] for b in between):
                                    c = A.imm_comment(treg, ha)
                                    if c:
                                        comment += "  " + c
                                        ncomments += 1
                                break
                            if hn in REG_MODIFIERS[src] or hn == "LD" + src:
                                break
                lines.append("        %-4s %-26s; %s" % (name.lower(), ops, comment))
                hist.append((name, mode, arg, had_label))
                o += ln
        else:
            fill = r["class"] in ("fill_zero", "fill_ff", "unused_ff")
            while o <= end:
                pc = BASE + o
                if pc in labels:
                    if pc in names:
                        lines.append("; %s" % names[pc][1])
                        named_used += 1
                    lines.append("%s:" % lname(pc))
                    nlab += 1
                nxt = end + 1
                for k in range(o + 1, end + 1):
                    if BASE + k in labels:
                        nxt = k
                        break
                if fill:
                    lines.append("        .res %d, $%02X" % (nxt - o, rom[o]))
                elif r["class"] == "pointer_table" and (nxt - o) % 2 == 0:
                    for q in range(o, nxt, 2):
                        w = rom[q] | rom[q + 1] << 8
                        lines.append("        .word %s" % cart_sym(w))
                elif r["class"] == "display_list":
                    q, ok, out = o, True, []
                    while q < nxt:
                        b = rom[q]
                        m = b & 0x0F
                        dli = " +DLI" if b & 0x80 else ""
                        if m == 0:
                            out.append("        .byte $%02X                       ; %d blank line(s)%s" % (b, ((b >> 4) & 7) + 1, dli))
                            q += 1
                        elif m == 1 and q + 2 < nxt:
                            w = rom[q + 1] | rom[q + 2] << 8
                            out.append("        .byte $%02X                       ; %s%s" % (b, "JVB (end of list)" if b & 0x40 else "JMP", dli))
                            out.append("        .word %s" % cart_sym(w))
                            q += 3
                        elif m > 1 and (b & 0x40) and q + 2 < nxt:
                            w = rom[q + 1] | rom[q + 2] << 8
                            out.append("        .byte $%02X                       ; %s, screen memory follows%s" % (b, M.MODE_NAMES[m], dli))
                            out.append("        .word %s" % ((A.ram_name(w) if w < 0x4000 else None) or "$%04X" % w))
                            q += 3
                        elif m > 1 and not (b & 0x40):
                            out.append("        .byte $%02X                       ; %s%s" % (b, M.MODE_NAMES[m], dli))
                            q += 1
                        else:
                            ok = False
                            break
                    if ok and q == nxt:
                        lines += out
                    else:
                        for q2 in range(o, nxt, 16):
                            lines.append("        .byte %s" % ",".join("$%02X" % b for b in rom[q2:min(q2 + 16, nxt)]))
                elif r["class"] == "sound_data":
                    lines.append("        ; four bytes per record: AUDF1, AUDC1, AUDF2, AUDC2")
                    for q in range(o, nxt, 4):
                        lines.append("        .byte %s" % ",".join("$%02X" % b for b in rom[q:min(q + 4, nxt)]))
                elif r["class"] in ("string", "text"):
                    for q in range(o, nxt, 16):
                        chunk = rom[q:min(q + 16, nxt)]
                        lines.append("        .byte %-63s; \"%s\"" % (",".join("$%02X" % b for b in chunk), "".join(A.screen_char(b) for b in chunk)))
                else:
                    for q in range(o, nxt, 16):
                        chunk = rom[q:min(q + 16, nxt)]
                        lines.append("        .byte %s" % ",".join("$%02X" % b for b in chunk))
                o = nxt
        lines.append("")
    stats = {"regions": len(regions), "instructions": len(decoded), "labels": nlab, "label_targets_skipped": skipped,
             "lines": len(lines), "named": len(names), "named_used": named_used, "register_comments": ncomments, "operands": dict(counts), "names": names}
    return "\n".join(lines) + "\n", CFG, stats


def main(argv):
    path, out, symbols_path = "Pac-Man.a52", os.path.join("src", "reconstruction"), None
    i = 0
    while i < len(argv):
        if argv[i] == "--out":
            out = argv[i + 1]
            i += 1
        elif argv[i] == "--symbols":
            symbols_path = argv[i + 1]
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
    print("wrote %s/pacman.s and pacman.cfg: %d regions, %d instructions, %d labels (%d named), %d register-constant comments, %d source lines" % (
        out, stats["regions"], stats["instructions"], stats["labels"], stats["named"], stats["register_comments"], stats["lines"]))
    print("label targets that fall inside an instruction (written numerically):", ["$%04X" % c for c in stats["label_targets_skipped"]] or "none")
    print("operand naming:", stats["operands"])
    if symbols_path:
        rows = ["# Symbol table of the reconstruction (generated by `python -I tools/gen_disasm.py --symbols docs/symbols.md`)", "",
                "**All names are INFERRED by analysis; none comes from the original source.** Hardware register names and the console's zero-page/RAM-vector",
                "names follow cc65's Atari 5200 headers (class B documentation); game-specific names rest on the evidence in the last column. Addresses are",
                "program addresses (ADR-0004). Names are replaced or refined when later stages give better evidence.", "",
                "| Name | Address | Kind | Meaning / evidence |", "|---|---|---|---|"]
        for a, (n, s, c) in sorted(A.OS_ZP.items()):
            rows.append("| `%s` | `$%02X` | console zero page | %s |" % (n, a, c))
        for a, n in sorted(A.OS_VECTORS.items()):
            rows.append("| `%s` | `$%04X` | console RAM vector | interrupt vector the firmware jumps through |" % (n, a))
        for a, (n, s, c) in sorted(A.GAME_ZP.items()):
            rows.append("| `%s` | `$%02X%s` | game zero page, inferred | %s |" % (n, a, " (+%d)" % s if s > 1 else "", c))
        for a, s, n, c in A.RAM_AREAS:
            rows.append("| `%s` | `$%04X` (+$%X) | RAM area, inferred | %s |" % (n, a, s, c))
        for a, (n, c) in sorted(stats["names"].items()):
            kind = "code" if a in A.CODE_NAMES else "display list" if n.startswith("DisplayList") else "data"
            rows.append("| `%s` | `$%04X` | %s, inferred | %s |" % (n, a, kind, c))
        rows += ["", "Hardware registers (names from the cc65 headers): GTIA `$C000-$C01F`, ANTIC `$D400-$D40F`, POKEY `$E800-$E80F`;", "read and write names differ where the hardware differs (for example `M0PF` is read, `HPOSP0` is written at the same address)."]
        open(symbols_path, "w", encoding="utf-8", newline="\n").write("\n".join(rows) + "\n")
        print("wrote", symbols_path)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
