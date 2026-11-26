#!/usr/bin/env python3
"""Self-test of the cc65 toolchain in tools/external/cc65 (Stage 10).

Assembles a tiny program, links it into a 16 KB image, disassembles it with da65, re-assembles the
disassembly and checks that the bytes are identical. Run: python -I tools/selftest_cc65.py
Exit code 0 = pass.
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "tools", "external", "cc65", "bin")
SRC = ('.setcpu "6502"\n.segment "CODE"\nstart: lda #$01\n sta $d400\nloop: inx\n bne loop\n jmp start\n'
       '.segment "VECT"\n.word start\n')
CFG = ('MEMORY { ROM: start=$8000, size=$4000, fill=yes, fillval=$FF, file="t.bin"; }\n'
       'SEGMENTS { CODE: load=ROM, type=ro; VECT: load=ROM, type=ro, start=$BFFE; }\n')
INF = 'GLOBAL { INPUTOFFS 0; INPUTSIZE 11; STARTADDR $8000; CPU "6502"; };\nRANGE { START $8000; END $800A; TYPE Code; };\n'
CFG2 = 'MEMORY { ROM: start=$8000, size=$B, file="r.bin"; }\nSEGMENTS { CODE: load=ROM, type=ro; }\n'


def run(tool, *args, cwd):
    subprocess.run([os.path.join(BIN, tool + ".exe"), *args], cwd=cwd, check=True)


def main():
    with tempfile.TemporaryDirectory() as d:
        for name, text in (("t.s", SRC), ("t.cfg", CFG), ("t.inf", INF), ("r.cfg", CFG2)):
            open(os.path.join(d, name), "w", newline="\n").write(text)
        run("ca65", "t.s", "-o", "t.o", cwd=d)
        run("ld65", "-C", "t.cfg", "t.o", "-o", "t.bin", cwd=d)
        run("da65", "-i", "t.inf", "t.bin", "-o", "t.dis", cwd=d)
        run("ca65", "t.dis", "-o", "r.o", cwd=d)
        run("ld65", "-C", "r.cfg", "r.o", "-o", "r.bin", cwd=d)
        a = open(os.path.join(d, "t.bin"), "rb").read()
        b = open(os.path.join(d, "r.bin"), "rb").read()
        ok = len(a) == 16384 and a[:11] == b
        print("image size:", len(a), "| round-trip bytes identical:", a[:11] == b)
        print("RESULT:", "PASS" if ok else "FAIL")
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
