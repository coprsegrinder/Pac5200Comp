#!/usr/bin/env python3
"""Stage 24 support: find the extent and expanded size of the compressed data streams the start-up code unpacks.

Two decoders were read from the program (docs/data-classification.md):
  A  routine $842A (stream pointer in zero page $44/$45, output pointer $46/$47):
       b < $80            literal byte b
       $80 <= b < $C0     run: (b & $3F) + 1 copies of the NEXT byte
       $C0 <= b < $FF     packed triple: output (b & $3F), then the high nibble and the low nibble of the NEXT byte
       $FF                end of stream
  B  routine $86CC (dictionary $9D75, 64 bytes):
       b < $40            output dictionary[b]
       b >= $40, != $FF   output dictionary[b & $3F] exactly (b >> 6) + 1 times
       $FF                end of stream
Streams (start addresses are the immediates the code stores into $44/$45, destinations into $46/$47):
  $81E1 -> RAM $0800 (decoder A, called inline at $8428), $8003 -> RAM $3000 (decoder B, $8476), $9DF9 -> RAM $1808 (decoder B, $8489).
This tool reports extents and sizes only. It does not write decoded data anywhere (decoded data is derived material).

Usage: python -I tools/decode_streams.py [rom]     Exit code 0 when every stream decodes to its terminator.
"""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_opcodes as T  # noqa: E402

DICT_ADDR = 0x9D75
STREAMS = [("A", 0x81E1, 0x0800, "decoder A at $842A, set up at $8420-$8426"),
           ("B", 0x8003, 0x3000, "decoder B at $86CC, set up at $8466-$8474"),
           ("B", 0x9DF9, 0x1808, "decoder B at $86CC, set up at $8479-$8487")]


def byte(rom, addr):
    o = T.cpu_to_offset(addr)
    if o is None:
        raise ValueError("stream leaves cartridge space at $%04X" % addr)
    return rom[o]


def decode_a(rom, start):
    p, out = start, []
    while True:
        b = byte(rom, p)
        if b < 0x80:
            out.append(b)
            p += 1
        elif b == 0xFF:
            return out, p
        elif b < 0xC0:
            out += [byte(rom, p + 1)] * ((b & 0x3F) + 1)
            p += 2
        else:
            n = byte(rom, p + 1)
            out += [b & 0x3F, n >> 4, n & 0x0F]
            p += 2


def decode_b(rom, start, dictionary):
    p, out = start, []
    while True:
        b = byte(rom, p)
        if b == 0xFF:
            return out, p
        if b < 0x40:
            out.append(dictionary[b])
        else:
            out += [dictionary[b & 0x3F]] * ((b >> 6) + 1)
        p += 1


def main(path):
    rom = open(path, "rb").read()
    if len(rom) != 16384:
        print("RESULT: not a 16 KB cartridge image")
        return 1
    dictionary = bytes(byte(rom, DICT_ADDR + i) for i in range(64))
    print("dictionary for decoder B: $%04X-$%04X (file 0x%04X-0x%04X), 64 bytes; next byte after it is the start of the message block (file 0x3DB4): %s" % (
        DICT_ADDR, DICT_ADDR + 63, T.cpu_to_offset(DICT_ADDR), T.cpu_to_offset(DICT_ADDR + 63), T.cpu_to_offset(DICT_ADDR + 64) == 0x3DB4))
    ok = True
    for kind, start, dest, note in STREAMS:
        try:
            out, end = decode_a(rom, start) if kind == "A" else decode_b(rom, start, dictionary)
        except (ValueError, IndexError) as e:
            print("stream $%04X: FAILED (%s)" % (start, e))
            ok = False
            continue
        so, eo = T.cpu_to_offset(start), T.cpu_to_offset(end)
        print("stream $%04X (file 0x%04X-0x%04X, %d bytes incl. terminator) -> %d bytes at RAM $%04X-$%04X  [decoder %s; %s]" % (
            start, so, eo, eo - so + 1, len(out), dest, dest + len(out) - 1, kind, note))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "Pac-Man.a52"))
