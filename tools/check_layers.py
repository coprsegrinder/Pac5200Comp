#!/usr/bin/env python3
"""Check the module structure of the port core against the layer order of docs/architecture.md (Stage 74).

  - the directories under src/port/core/{include/pm,src} are exactly the modules of tools/architecture.py ORDER (the module `main`
    lives in `main_loop`), each with a header and a source file, and all are listed in src/port/core/CMakeLists.txt
  - a module's files include only their own module, modules below it in the order, and the shared headers `pm/ram.hpp`,
    `pm/rom.hpp`, `pm/core.hpp`, `pm/sha256.hpp`, `pm/ram_access.hpp`, `pm/types.hpp`, `pm/tables.hpp`, `pm/views.hpp` (no upward include)

Usage: python -I tools/check_layers.py [--mutations] [root]
"""
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import architecture as AR  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALIAS = {"main": "main_loop"}
DIRS = [ALIAS.get(m, m) for m in AR.ORDER]
SHARED = {"ram.hpp", "rom.hpp", "core.hpp", "sha256.hpp", "ram_access.hpp", "types.hpp", "tables.hpp", "views.hpp", "hardware.hpp"}


def check(root):
    core = os.path.join(root, "src", "port", "core")
    problems = []
    inc, src = os.path.join(core, "include", "pm"), os.path.join(core, "src")
    have_h = {d for d in os.listdir(inc) if os.path.isdir(os.path.join(inc, d))}
    have_s = {d for d in os.listdir(src) if os.path.isdir(os.path.join(src, d))}
    if have_h != set(DIRS) or have_s != set(DIRS):
        problems.append("module directories differ from the layer order: headers %s sources %s" % (sorted(have_h ^ set(DIRS)), sorted(have_s ^ set(DIRS))))
    cm = open(os.path.join(core, "CMakeLists.txt")).read()
    listed = set(re.search(r"set\(PM_MODULES ([^)]*)\)", cm).group(1).split())
    if listed != set(DIRS):
        problems.append("CMakeLists.txt PM_MODULES differs: %s" % sorted(listed ^ set(DIRS)))
    index = {d: i for i, d in enumerate(DIRS)}
    n_files = 0
    for d in DIRS:
        for folder, ext in ((os.path.join(inc, d), ".hpp"), (os.path.join(src, d), ".cpp")):
            f = os.path.join(folder, d + ext)
            if not os.path.exists(f):
                problems.append("missing %s" % os.path.relpath(f, root))
        for folder in (os.path.join(inc, d), os.path.join(src, d)):
            if not os.path.isdir(folder):
                continue
            for fn in os.listdir(folder):
                n_files += 1
                for line in open(os.path.join(folder, fn), encoding="utf-8"):
                    m = re.match(r'\s*#\s*include\s+"pm/([^"]+)"', line)
                    if not m:
                        continue
                    target = m.group(1)
                    other = target.split("/")[0] if "/" in target else None
                    if other is None:
                        if target not in SHARED:
                            problems.append("%s includes unknown shared header %s" % (fn, target))
                    elif other not in index:
                        problems.append("%s includes unknown module %s" % (fn, other))
                    elif index[other] < index[d]:
                        problems.append("%s (module %s) includes %s from a module above it" % (fn, d, target))
    return problems, n_files


def main(argv):
    if "--mutations" in argv:
        out = []
        for label, rel, add in (("a lower module includes a module above it (ghosts includes session)", "src/ghosts/ghosts.cpp", '#include "pm/session/session.hpp"\n'),
                                ("the shared module includes a game module (common includes player)", "include/pm/common/common.hpp", '#include "pm/player/player.hpp"\n')):
            tmp = tempfile.mkdtemp(prefix="layers_")
            shutil.copytree(os.path.join(ROOT, "src"), os.path.join(tmp, "src"))
            p = os.path.join(tmp, "src", "port", "core", *rel.split("/"))
            open(p, "a").write(add)
            probs, _ = check(tmp)
            out.append((label, bool(probs)))
        tmp = tempfile.mkdtemp(prefix="layers_")
        shutil.copytree(os.path.join(ROOT, "src"), os.path.join(tmp, "src"))
        shutil.rmtree(os.path.join(tmp, "src", "port", "core", "src", "death"))
        out.append(("a module directory is missing", bool(check(tmp)[0])))
        for label, ok in out:
            print(("PASS " if ok else "FAIL ") + label)
        return 0 if all(o[1] for o in out) else 1
    root = argv[1] if len(argv) > 1 and not argv[1].startswith("--") else ROOT
    probs, n = check(root)
    for p in probs:
        print("FAIL " + p)
    print("RESULT:", "PASS (%d module files, %d modules, no upward include)" % (n, len(DIRS)) if not probs else "FAIL (%d)" % len(probs))
    return 1 if probs else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
