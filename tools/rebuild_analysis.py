"""Remake, from the user's ROM alone, the part of analysis/ that needs no emulator (Stage 99; ADR-0001 point 3).

The analysis database (analysis/db), the annotated source (src/reconstruction) and the test vectors of the routine tests
(analysis/step39). What was recorded from Altirra (step28, 29, 49, 51, 52, 56) is not remade here: docs/building.md section 6.

Usage: python -I tools/rebuild_analysis.py      needs Pac-Man.a52 in the main folder; cc65 for the last check
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# each tool reads what the ones before it wrote
STEPS = (["verify_rom"], ["build_regions"], ["build_cfg"], ["loops"], ["functions"], ["calling"], ["relations"], ["variables"],
         ["stack_heap"], ["pointers"], ["arrays"], ["tables"], ["gen_disasm"], ["oracle_vectors", "--write"], ["gen_ram", "--check"],
         ["build_reconstruction"])


def main():
    for step in STEPS:
        name, args = step[0], step[1:]
        if name == "build_reconstruction" and not os.path.isdir(os.path.join(ROOT, "tools", "external", "cc65")):
            print("skip %s: no cc65 in tools/external" % name)
            continue
        done = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", name + ".py")] + args, cwd=ROOT,
                              capture_output=True, text=True)
        print("%s %s" % ("ok  " if done.returncode == 0 else "FAIL", name))
        if done.returncode != 0:
            print((done.stdout + done.stderr)[-3000:])
            return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
