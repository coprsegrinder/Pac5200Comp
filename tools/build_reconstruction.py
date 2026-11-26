#!/usr/bin/env python3
"""The bit-exact gate: assemble the reconstruction and compare it with the original ROM.

Usage: python -I tools/build_reconstruction.py [rom] [--src src/reconstruction] [--build build] [--no-generate]
Steps: (1) generate the source with tools/gen_disasm.py (unless --no-generate), (2) ca65 and ld65 from tools/external/cc65,
(3) compare the 16 KB result with the ROM by size and SHA-256 and report the first differing offset if any.
Exit code 0 = the reassembled file is byte-identical to the ROM, 1 = anything else.
The build output goes to build/ (git-ignored); both the ROM and the output stay local.
"""
import hashlib
import os
import subprocess
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)


def main(argv):
    rom_path, src, build, generate = os.path.join(ROOT, "Pac-Man.a52"), os.path.join(ROOT, "src", "reconstruction"), os.path.join(ROOT, "build"), True
    i = 0
    while i < len(argv):
        if argv[i] == "--src":
            src = argv[i + 1]
            i += 1
        elif argv[i] == "--build":
            build = argv[i + 1]
            i += 1
        elif argv[i] == "--no-generate":
            generate = False
        else:
            rom_path = argv[i]
        i += 1
    rom = open(rom_path, "rb").read()
    if generate:
        import gen_disasm as G
        s, cfg, stats = G.generate(rom)
        os.makedirs(src, exist_ok=True)
        open(os.path.join(src, "pacman.s"), "w", newline="\n").write(s)
        open(os.path.join(src, "pacman.cfg"), "w", newline="\n").write(cfg)
        print("generated source: %d lines, %d instructions, %d labels" % (stats["lines"], stats["instructions"], stats["labels"]))
    bindir = os.path.join(ROOT, "tools", "external", "cc65", "bin")
    ca65, ld65 = os.path.join(bindir, "ca65.exe"), os.path.join(bindir, "ld65.exe")
    if not (os.path.exists(ca65) and os.path.exists(ld65)):
        print("RESULT: FAIL (cc65 not installed, see docs/tooling.md)")
        return 1
    os.makedirs(build, exist_ok=True)
    obj, out = os.path.join(build, "pacman.o"), os.path.join(build, "pacman.a52")
    for p in (obj, out):
        if os.path.exists(p):
            os.remove(p)
    r = subprocess.run([ca65, os.path.join(src, "pacman.s"), "-o", obj], capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0:
        print("ca65 failed:\n" + (r.stdout + r.stderr)[:3000])
        print("RESULT: FAIL (assembler errors)")
        return 1
    r = subprocess.run([ld65, "-C", os.path.join(src, "pacman.cfg"), obj, "-o", out], capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0:
        print("ld65 failed:\n" + (r.stdout + r.stderr)[:3000])
        print("RESULT: FAIL (linker errors)")
        return 1
    new = open(out, "rb").read()
    h_new, h_rom = hashlib.sha256(new).hexdigest().upper(), hashlib.sha256(rom).hexdigest().upper()
    print("original ROM : %d bytes  SHA-256 %s" % (len(rom), h_rom))
    print("reassembled  : %d bytes  SHA-256 %s" % (len(new), h_new))
    if new == rom:
        print("RESULT: PASS (byte-identical)")
        return 0
    diff = [k for k in range(min(len(new), len(rom))) if new[k] != rom[k]]
    print("differences: %d bytes; first at file offset %s" % (len(diff), hex(diff[0]) if diff else "n/a (length differs)"))
    print("RESULT: FAIL (not identical)")
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
