#!/usr/bin/env python3
"""Build and check the portable core with every configured toolchain (Stage 73-74).

  presets     configure, build (warnings are errors) and run the tests with gcc-debug, gcc-release, clang-debug, clang-release
  format      clang-format --dry-run --Werror on every port and test source (the committed ram.hpp is generated and excluded)
  layout      tools/gen_ram.py --check: the committed ram.hpp equals the one generated from the symbol table and variable database
  layers      tools/check_layers.py: modules and includes follow the layer order
  mutations   (--mutations) a wrong field offset must break the build, a drifted header must fail the layout check, a badly formatted
              file must fail the format check, a flipped ROM bit must fail the ROM test

Usage: python -I tools/build_port.py [--presets a,b] [--mutations] [--clean]
"""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRESETS = ["gcc-debug", "gcc-release", "clang-debug", "clang-release"]
TOOLS = os.path.join(ROOT, "tools")


def run(cmd, cwd=ROOT, timeout=900):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=timeout)
    return r.returncode, (r.stdout or "") + (r.stderr or "")


def sources():
    pats = ["src/port/core/src/*.cpp", "src/port/core/src/*/*.cpp", "src/port/core/include/pm/*.hpp", "src/port/core/include/pm/*/*.hpp", "tests/*.cpp", "tests/*.hpp"]
    out = []
    for p in pats:
        out += glob.glob(os.path.join(ROOT, p))
    return sorted(f for f in out if not f.endswith(os.path.join("pm", "ram.hpp")))


def checks(presets, clean=False):
    res = []
    for p in presets:
        if clean:
            shutil.rmtree(os.path.join(ROOT, "build", p), ignore_errors=True)
        rc, o1 = run(["cmake", "--preset", p])
        rc2, o2 = run(["cmake", "--build", "--preset", p]) if rc == 0 else (1, "")
        rc3, o3 = run(["ctest", "--preset", p]) if rc2 == 0 else (1, "")
        tail = [l for l in o3.splitlines() if "tests passed" in l or "tests failed" in l]
        res.append(("B: preset %s configures, builds with warnings as errors and passes its tests" % p, rc == 0 and rc2 == 0 and rc3 == 0,
                    (tail[0].strip() if tail else (o1 + o2 + o3)[-300:])))
    rc, o = run(["clang-format", "--dry-run", "--Werror"] + sources())
    res.append(("B: every port and test source is formatted as `.clang-format` says (LLVM, 4 spaces, 120 columns)", rc == 0, "%d files" % len(sources()) if rc == 0 else o[:300]))
    rc, o = run([sys.executable, "-I", os.path.join(TOOLS, "gen_ram.py"), "--check"])
    res.append(("B: the committed RAM layout header equals the one generated from the symbol table and the variable database", rc == 0, o.strip()[:200]))
    rc, o = run([sys.executable, "-I", os.path.join(TOOLS, "check_layers.py")])
    res.append(("B: the module directories match the layer order and no module includes a module above it", rc == 0, o.strip().splitlines()[-1][:200]))
    return res


def mutations():
    out = []
    # 1. a wrong offset in a temporary copy of the header must stop the compiler
    hdr = os.path.join(ROOT, "src", "port", "core", "include")
    text = open(os.path.join(hdr, "pm", "ram.hpp"), encoding="utf-8").read()
    bad = text.replace("offsetof(Ram, pass_counter) == 0x00DE", "offsetof(Ram, pass_counter) == 0x00DF")
    d = tempfile.mkdtemp(prefix="ram_mut_")
    os.makedirs(os.path.join(d, "pm"))
    open(os.path.join(d, "pm", "ram.hpp"), "w").write(bad)
    open(os.path.join(d, "t.cpp"), "w").write('#include "pm/ram.hpp"\nint main() { return 0; }\n')
    rc, _ = run(["g++", "-std=c++17", "-fsyntax-only", "-I", d, os.path.join(d, "t.cpp")])
    out.append(("a wrong offset in the RAM header is a compile error (static_assert)", bad != text and rc != 0))
    # 2. a hand-edited header fails the drift check
    p = os.path.join(hdr, "pm", "ram.hpp")
    saved = open(p, encoding="utf-8", newline="").read()
    try:
        open(p, "w", encoding="utf-8", newline="").write(saved.replace("uint8_t pass_counter;", "uint8_t pass_counterx;", 1))
        rc, _ = run([sys.executable, "-I", os.path.join(TOOLS, "gen_ram.py"), "--check"])
    finally:
        open(p, "w", encoding="utf-8", newline="").write(saved)
    out.append(("a hand-edited RAM header fails the layout check", rc != 0))
    # 3. an unformatted copy fails clang-format
    d2 = tempfile.mkdtemp(prefix="fmt_mut_")
    shutil.copy(os.path.join(ROOT, ".clang-format"), d2)
    open(os.path.join(d2, "x.cpp"), "w").write("int  main( ){return   0;}\n")
    rc, _ = run(["clang-format", "--dry-run", "--Werror", os.path.join(d2, "x.cpp")], cwd=d2)
    out.append(("an unformatted source fails the format check", rc != 0))
    # 4. a ROM with one flipped bit is rejected (the ROM test reads a modified copy)
    exe = os.path.join(ROOT, "build", "gcc-debug", "tests", "test_rom.exe")
    rom = os.path.join(ROOT, "Pac-Man.a52")
    if os.path.exists(exe) and os.path.exists(rom):
        data = bytearray(open(rom, "rb").read())
        data[100] ^= 1
        bad_rom = os.path.join(tempfile.mkdtemp(prefix="rom_mut_"), "x.a52")
        open(bad_rom, "wb").write(bytes(data))
        rc, o = run([exe, bad_rom])
        out.append(("a ROM with one flipped bit makes the ROM test fail", rc != 0))
    else:
        out.append(("a ROM with one flipped bit makes the ROM test fail (not run: build or ROM missing)", False))
    return out


def main(argv):
    presets = PRESETS
    if "--presets" in argv:
        presets = argv[argv.index("--presets") + 1].split(",")
    if "--mutations" in argv:
        out = mutations()
        for label, ok in out:
            print(("PASS " if ok else "FAIL ") + label)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks(presets, "--clean" in argv):
        print(("PASS " if ok else "FAIL ") + n + " :: " + t)
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
