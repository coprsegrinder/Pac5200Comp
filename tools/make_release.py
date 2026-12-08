"""Make the release package (Stage 99): release/pacman5200-<version>/ and the same as a zip.

A fresh release build with g++, its tests, a second build that must give the same program byte for byte, then the files a
player needs, their SHA-256 and what they were made from. The package holds no cartridge image, but the program contains the
bytes of the 5200.rom it was built with: it is for private use and is not published (ADR-0001, docs/known-issues.md K-001).

Usage: python -I tools/make_release.py [--allow-dirty]      --allow-dirty: build with changes that are not committed
"""
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

VERSION = "1.0.0"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = "pacman5200-" + VERSION
SDL = os.path.join(ROOT, "tools", "external", "sdl2", "SDL2-2.32.10")

PLAY = """Pac-Man (Atari 5200) native Windows port %s

PRIVATE COPY. Do not share: the program contains data of the console firmware it was built with.

To play: put your cartridge image, named Pac-Man.a52, in this folder and start pacman5200.exe.

Keys: Enter = START, P = PAUSE, Backspace = RESET, 0-9 = keypad, F2 = *, F3 = #, arrows or WASD = stick,
F11 = fullscreen or window, Escape = menu. Gamepads: see the Controls page of the menu.

The program writes only the folder "save" beside itself (settings and achievements).
Needs 64-bit Windows; the CRT shaders also need an OpenGL 4.5 driver.

Licences: SDL2 (zlib), SDL2-LICENSE.txt; the CRT shaders (GPL-2.0), third-party/crt-shaders/.
""" % VERSION


def run(*args, **kw):
    return subprocess.run(list(args), cwd=ROOT, check=True, **kw)


def output(*args):
    return run(*args, capture_output=True, text=True).stdout.strip()


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def build(folder):
    shutil.rmtree(folder, ignore_errors=True)
    run("cmake", "-S", ".", "-B", folder, "-G", "Ninja", "-DCMAKE_CXX_COMPILER=g++", "-DCMAKE_BUILD_TYPE=Release",
        stdout=subprocess.DEVNULL)
    run("cmake", "--build", folder, stdout=subprocess.DEVNULL)
    return os.path.join(folder, "src", "port", "app", "pacman5200.exe")


def files_of(folder):
    found = []
    for base, _, names in os.walk(folder):
        found += [os.path.relpath(os.path.join(base, n), folder).replace("\\", "/") for n in names]
    return sorted(found)


def main(argv):
    dirty = output("git", "status", "--porcelain")
    if dirty and "--allow-dirty" not in argv:
        print("RESULT: FAIL: there are changes that are not committed (--allow-dirty to build all the same)")
        return 1
    for needed in ("5200.rom", "Pac-Man.a52"):
        if not os.path.exists(os.path.join(ROOT, needed)):
            print("RESULT: FAIL: %s is not in the main folder" % needed)
            return 1

    print("building and testing")
    first = os.path.join(ROOT, "build", "release-package")
    program = build(first)
    run("ctest", "--test-dir", first, "--output-on-failure")
    print("building a second time")
    with tempfile.TemporaryDirectory() as tmp:
        again = build(os.path.join(tmp, "b"))
        if sha256(program) != sha256(again):
            print("RESULT: FAIL: two builds of the same source differ")
            return 1

    imports = [l.split()[-1] for l in output("objdump", "-p", program).splitlines() if "DLL Name" in l]
    foreign = [d for d in imports if d != "SDL2.dll" and not (d.startswith("api-ms-win-") or d == "KERNEL32.dll")]
    if foreign:
        print("RESULT: FAIL: the program needs libraries the package does not hold: %s" % ", ".join(foreign))
        return 1

    # SDL2.dll first: the linker got its import library by a relative name, so the order does not depend on folders
    if imports[:1] != ["SDL2.dll"]:
        print("RESULT: FAIL: the import order depends on where the project is (see src/port/app/CMakeLists.txt)")
        return 1

    package = os.path.join(ROOT, "release", NAME)
    shutil.rmtree(package, ignore_errors=True)
    os.makedirs(package)
    shutil.copy2(program, package)
    shutil.copy2(os.path.join(SDL, "x86_64-w64-mingw32", "bin", "SDL2.dll"), package)
    shutil.copy2(os.path.join(SDL, "LICENSE.txt"), os.path.join(package, "SDL2-LICENSE.txt"))
    shutil.copytree(os.path.join(ROOT, "third-party", "crt-shaders"), os.path.join(package, "third-party", "crt-shaders"))
    with open(os.path.join(package, "README.txt"), "w", newline="\r\n") as f:
        f.write(PLAY)
    with open(os.path.join(package, "BUILD-INFO.txt"), "w", newline="\r\n") as f:
        f.write("version %s\ncommit %s%s\n" % (VERSION, output("git", "rev-parse", "HEAD"),
                                               " with changes that are not committed" if dirty else ""))
        for tool in ("g++", "cmake", "ninja"):
            f.write("%s: %s\n" % (tool, output(tool, "--version").splitlines()[0]))
        f.write("SDL2 2.32.10\n")
        for given in ("Pac-Man.a52", "5200.rom"):
            f.write("built and tested with %s, SHA-256 %s\n" % (given, sha256(os.path.join(ROOT, given))))
    listed = files_of(package)
    with open(os.path.join(package, "SHA256SUMS.txt"), "w", newline="\n") as f:
        for name in listed:
            f.write("%s  %s\n" % (sha256(os.path.join(package, name)), name))

    # the package as it will be used: in a folder of its own, with the cartridge image put beside it
    print("running the package")
    with tempfile.TemporaryDirectory() as tmp:
        trial = os.path.join(tmp, NAME)
        shutil.copytree(package, trial)
        shutil.copy2(os.path.join(ROOT, "Pac-Man.a52"), trial)
        subprocess.run([os.path.join(trial, "pacman5200.exe"), "--headless", "--mute", "--start-at", "440", "--frames", "1500"],
                       cwd=trial, check=True, stdout=subprocess.DEVNULL, timeout=300)
        shaders = os.path.join(first, "src", "port", "app", "test_slang_driver.exe")
        code = subprocess.run([shaders, os.path.join(trial, "third-party", "crt-shaders")], stdout=subprocess.DEVNULL).returncode
        if code not in (0, 77):
            print("RESULT: FAIL: the packaged shaders do not compile")
            return 1

    archive = os.path.join(ROOT, "release", NAME + ".zip")
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for name in files_of(package):
            info = zipfile.ZipInfo(NAME + "/" + name, date_time=(1980, 1, 1, 0, 0, 0))  # no file times: repeatable
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(os.path.join(package, name), "rb") as f:
                z.writestr(info, f.read())
    print("%d files in release/%s" % (len(files_of(package)), NAME))
    print("pacman5200.exe %s" % sha256(os.path.join(package, "pacman5200.exe")))
    print("%s.zip %s" % (NAME, sha256(archive)))
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
