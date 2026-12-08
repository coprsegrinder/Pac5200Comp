"""The long-term archive (Stage 100): everything needed to examine, build and run the project, in one folder.

    python -I tools/make_archive.py                    makes archive/pacman5200-<date>-<commit>/
    python -I tools/make_archive.py --verify DIR       checks every archived file against its recorded SHA-256
    python -I tools/make_archive.py --restore DIR NEW  unpacks it into the new folder NEW (project/ and toolchain/)

The archive holds the cartridge image, the firmware and material derived from them: it is private (ADR-0001). It is not in
the repository; keep a copy on another drive.
"""
import datetime
import hashlib
import io
import os
import shutil
import subprocess
import sys
import tarfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GIVEN = ("Pac-Man.a52", "5200.rom", "Decompilation steps.txt")

RESTORE = """# Restoring this archive

Private: it holds the cartridge image, the console firmware and material derived from them.

1. Check it: `python -I make_archive.py --verify <this folder>`
2. Unpack it: `python -I make_archive.py --restore <this folder> <a new folder>`
3. Put `<new folder>\\toolchain\\mingw64\\bin` first on the PATH (g++, clang++, CMake, Ninja, clang-format).
4. In `<new folder>\\project`: `cmake --preset gcc-release`, `cmake --build --preset gcc-release`, `ctest --preset gcc-release`. Have Python on the PATH when configuring: without it the test `crt_shaders` is not made (64 tests instead of 65).
5. Documentation: `project\\docs\\README.md`.

Not in the archive: Windows; Python (the version used is in `VERSIONS.txt`; numpy and Pillow are needed by two tools only);
Git, which step 2 needs.

| Part | Holds |
|---|---|
| `repository.bundle` | the repository with its whole history (`git clone repository.bundle`) |
| `original.tar.xz` | the cartridge image, the firmware, the supplied method |
| `local.tar.xz` | `analysis/`, `src/reconstruction/`, the downloaded tools `tools/external/` (SDL2, cc65, Altirra and its settings) |
| `toolchain.tar.xz` | the compiler collection used |
| `release.tar.xz` | the release package, if one had been made |
| `changes.tar.xz` | only if the archive was made with changes that were not committed: those files |
| `FILES.sha256` | every file inside the parts |
| `PARTS.sha256` | the parts themselves |
"""


def git(*args, cwd=ROOT):
    return subprocess.run(["git"] + list(args), cwd=cwd, check=True, capture_output=True, text=True).stdout


def sha256(path):
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def walk(top):
    """The files under top (or top itself), in a fixed order."""
    if os.path.isfile(top):
        return [top]
    found = []
    for base, folders, names in os.walk(top):
        folders[:] = [d for d in folders if d != "__pycache__"]
        found += [os.path.join(base, n) for n in names]
    return sorted(found)


def pack(folder, part, items, listing):
    """items: (path on disk, name in the archive)."""
    count = 0
    with tarfile.open(os.path.join(folder, part), "w:xz", preset=3) as tar:
        for top, name in items:
            for path in walk(top):
                inside = name if path == top else name + "/" + os.path.relpath(path, top).replace("\\", "/")
                with open(path, "rb") as f:
                    data = f.read()
                info = tar.gettarinfo(path, inside)
                info.size, info.uid, info.gid, info.uname, info.gname = len(data), 0, 0, "", ""
                tar.addfile(info, io.BytesIO(data))
                listing.append("%s  %s:%s" % (hashlib.sha256(data).hexdigest(), part, inside))
                count += 1
    print("%s: %d files, %d MB" % (part, count, os.path.getsize(os.path.join(folder, part)) // 1000000))


def make():
    commit = git("rev-parse", "--short", "HEAD").strip()
    changed = [p for p in git("ls-files", "-z", "-m", "-o", "--exclude-standard").split("\0") if p]
    changed = sorted({p for p in changed if os.path.exists(os.path.join(ROOT, p))})
    folder = os.path.join(ROOT, "archive", "pacman5200-%s-%s" % (datetime.date.today().isoformat(), commit))
    if os.path.exists(folder):
        print("RESULT: FAIL: %s exists" % folder)
        return 1
    os.makedirs(folder)
    listing = []
    git("bundle", "create", os.path.join(folder, "repository.bundle"), "--all")
    pack(folder, "original.tar.xz", [(os.path.join(ROOT, n), n) for n in GIVEN], listing)
    local = [d for d in ("analysis", "src/reconstruction", "tools/external") if os.path.isdir(os.path.join(ROOT, d))]
    pack(folder, "local.tar.xz", [(os.path.join(ROOT, d), d) for d in local], listing)
    compiler = os.path.dirname(os.path.dirname(os.path.abspath(shutil.which("g++"))))
    pack(folder, "toolchain.tar.xz", [(compiler, "mingw64")], listing)
    packages = [n for n in os.listdir(os.path.join(ROOT, "release")) if n != ".gitkeep"]
    if packages:
        pack(folder, "release.tar.xz", [(os.path.join(ROOT, "release", n), "release/" + n) for n in sorted(packages)], listing)
    if changed:
        pack(folder, "changes.tar.xz", [(os.path.join(ROOT, p), p) for p in changed], listing)
    with open(os.path.join(folder, "VERSIONS.txt"), "w", newline="\n") as f:
        f.write("commit %s%s\n" % (git("rev-parse", "HEAD").strip(), " plus changes.tar.xz" if changed else ""))
        f.write("python %s\n" % sys.version.split()[0])
        for tool in ("git", "g++", "clang++", "cmake", "ninja", "clang-format"):
            out = subprocess.run([tool, "--version"], capture_output=True, text=True).stdout
            f.write("%s: %s\n" % (tool, out.splitlines()[0] if out else "?"))
    with open(os.path.join(folder, "RESTORE.md"), "w", newline="\n") as f:
        f.write(RESTORE)
    shutil.copy2(os.path.abspath(__file__), folder)
    with open(os.path.join(folder, "FILES.sha256"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(listing) + "\n")
    parts = sorted(n for n in os.listdir(folder) if n != "PARTS.sha256")
    with open(os.path.join(folder, "PARTS.sha256"), "w", newline="\n") as f:
        for n in parts:
            f.write("%s  %s\n" % (sha256(os.path.join(folder, n)), n))
    print("RESULT: PASS: %s" % folder)
    return 0


def verify(folder):
    bad = 0
    with open(os.path.join(folder, "PARTS.sha256")) as f:
        for line in f.read().split("\n"):
            if line:
                digest, name = line.split("  ", 1)
                path = os.path.join(folder, name)
                if not os.path.exists(path) or sha256(path) != digest:
                    print("damaged or missing: %s" % name)
                    bad += 1
    wanted = {}
    with open(os.path.join(folder, "FILES.sha256"), encoding="utf-8") as f:
        for line in f.read().split("\n"):
            if line:
                digest, name = line.split("  ", 1)
                wanted[name] = digest
    seen = 0
    for part in sorted({n.split(":", 1)[0] for n in wanted}):
        with tarfile.open(os.path.join(folder, part)) as tar:
            for member in tar:
                if member.isfile():
                    key = part + ":" + member.name
                    if wanted.get(key) != hashlib.sha256(tar.extractfile(member).read()).hexdigest():
                        print("differs: %s" % key)
                        bad += 1
                    seen += 1
    if seen != len(wanted):
        print("%d files listed, %d found" % (len(wanted), seen))
        bad += 1
    print("%d files checked" % seen)
    print("RESULT: " + ("FAIL" if bad else "PASS"))
    return 1 if bad else 0


def restore(folder, target):
    if os.path.exists(target):
        print("RESULT: FAIL: %s exists" % target)
        return 1
    project = os.path.join(target, "project")
    os.makedirs(target)
    git("clone", "-q", os.path.abspath(os.path.join(folder, "repository.bundle")), os.path.abspath(project), cwd=target)
    for part, where in (("original.tar.xz", project), ("local.tar.xz", project), ("changes.tar.xz", project),
                        ("release.tar.xz", project), ("toolchain.tar.xz", os.path.join(target, "toolchain"))):
        path = os.path.join(folder, part)
        if os.path.exists(path):
            print("unpacking %s" % part)
            with tarfile.open(path) as tar:
                tar.extractall(where, filter="data")
    print("RESULT: PASS")
    return 0


def main(argv):
    if not argv:
        return make()
    if argv[0] == "--verify" and len(argv) == 2:
        return verify(argv[1])
    if argv[0] == "--restore" and len(argv) == 3:
        return restore(argv[1], argv[2])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
