#!/usr/bin/env python3
"""Stage 11/12 analysis: file format, cartridge layout and header of the ROM image.

Usage: python -I tools/analyze_rom_layout.py [path-to-rom]
Prints facts derived from the ROM bytes and checks them. Exit code 0 = all checks pass.
Contains no ROM data itself; it only reads the file given.

Cartridge memory layout used (finding F-029, as observed in Altirra 4.40 and consistent with the
firmware's use of $BFE8-$BFFF): the 16 KB file is two 8 KB chips,
  file 0x0000-0x1FFF -> CPU $4000-$5FFF, mirrored at $6000-$7FFF
  file 0x2000-0x3FFF -> CPU $8000-$9FFF, mirrored at $A000-$BFFF
Header fields (documented by cc65 and read by the 5200 firmware): name 20 bytes at $BFE8,
year 2 bytes at $BFFC-$BFFD, entry vector at $BFFE-$BFFF (little-endian).
"""
import sys

CHIP = 0x2000


def cpu_to_offset(addr):
    """Map a CPU address in cartridge space to a file offset, or None if not cartridge ROM."""
    if 0x4000 <= addr <= 0x7FFF:
        return addr & 0x1FFF
    if 0x8000 <= addr <= 0xBFFF:
        return CHIP + (addr & 0x1FFF)
    return None


def runs(data, value, minlen):
    out, i = [], 0
    while i < len(data):
        if data[i] == value:
            j = i
            while j < len(data) and data[j] == value:
                j += 1
            if j - i >= minlen:
                out.append((i, j - 1))
            i = j
        else:
            i += 1
    return out


def screen_text(bs):
    """Decode ANTIC text-mode screen codes: low 6 bits = ASCII-0x20, top 2 bits = colour set."""
    return "".join(chr((b & 0x3F) + 0x20) for b in bs)


def main(path):
    d = open(path, "rb").read()
    checks = []

    def check(name, ok, detail=""):
        checks.append(ok)
        print("%-4s %s %s" % ("PASS" if ok else "FAIL", name, detail))

    print("== Stage 11: file format ==")
    check("size is exactly 16384 (no container header)", len(d) == 16384, "(%d bytes)" % len(d))
    check("no 'CART' container magic", d[:4] != b"CART")
    if len(d) != 16384:
        print("RESULT: not a 16 KB image; header analysis skipped")
        return 1
    ff = runs(d, 0xFF, 64)
    zz = runs(d, 0x00, 64)
    print("     FF runs >=64:", ["$%04X-$%04X" % r for r in ff])
    print("     00 runs >=64:", ["$%04X-$%04X" % r for r in zz])
    check("file offsets 0x0000-0x0FFF are all FF (unused first 4 KB)", d[:0x1000] == b"\xff" * 0x1000)
    check("the two 8 KB chips differ", d[:CHIP] != d[CHIP:])

    print("== Stage 12: cartridge header (as documented, read from CPU $BFE8-$BFFF) ==")
    name = bytes(d[cpu_to_offset(0xBFE8 + i)] for i in range(20))
    year = bytes(d[cpu_to_offset(0xBFFC + i)] for i in range(2))
    entry = d[cpu_to_offset(0xBFFE)] | (d[cpu_to_offset(0xBFFF)] << 8)
    print("     name bytes  :", name.hex(" "))
    print("     name decoded: %r (colour bits %s)" % (screen_text(name).strip(), sorted({b >> 6 for b in name})))
    print("     year bytes  :", year.hex(" "), "-> %r" % screen_text(year))
    print("     entry vector: $%04X" % entry)
    check("header at CPU $BFE8-$BFFF equals the last 24 bytes of the file", d[-24:] == name + year + bytes([entry & 255, entry >> 8]))
    check("$BFFD is not $FF (normal cartridge, not 'diagnostic' per firmware test at $FD28)", year[1] != 0xFF)
    off = cpu_to_offset(entry)
    check("entry vector points into cartridge ROM", off is not None, "(file offset %s)" % (hex(off) if off is not None else "none"))
    if off is not None:
        check("entry target is not erased (FF) data", d[off:off + 4] != b"\xff" * 4)
        print("     bytes at entry:", d[off:off + 12].hex(" "))
    check("entry would be inside erased data if the file were mapped linearly at $8000 (why the 2-chip mapping matters)",
          d[entry - 0x8000: entry - 0x8000 + 4] == b"\xff" * 4)
    print("RESULT:", "ALL CHECKS PASS" if all(checks) else "SOME CHECKS FAILED")
    return 0 if all(checks) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "Pac-Man.a52"))
