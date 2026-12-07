#!/usr/bin/env python3
"""Plants faults, one at a time, in the headers of the modernization (src/port/app) and sees whether the tests notice (Step 76).

For each module a fixed, seeded sample of small changes is made to the source one by one -- `==` for `!=`, `<` for `<=`,
`&&` for `||`, `+` for `-`, `true` for `false`, a number one more -- the tests of the module are built and run, and the
change is undone. A change the compiler refuses is not counted. A change the tests do not notice (a "survivor") is
listed: either the tests are missing something (a test is added) or the change makes no difference (an equivalent
change, written down with its reason in docs/mutation-run.md).

  python -I tools/mutation_run.py [--per N] [--only module,module] [--out file.md]

Takes about 15 s a change. The source files are put back exactly (and always, also when the run is stopped).
"""
import os
import random
import re
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.join(ROOT, "src", "port", "app")
PRESET = "gcc-release"

# module: (the headers, the test programs to build, the ctest names to run)
MODULES = {
    "settings": (["settings.hpp"], ["test_settings"], ["settings"]),
    "menu": (["menu.hpp"], ["test_menu", "test_pinned_pictures"], ["menu", "pinned_pictures"]),
    "picture_fit": (["picture_fit.hpp", "canvas_downsample.hpp"], ["test_picture_fit"], ["picture_fit"]),
    "png": (["png.hpp"], ["test_png"], ["png"]),
    "slang": (["slang.hpp"], ["test_slang"], ["slang"]),
    "toast": (["toast.hpp"], ["test_toast", "test_pinned_pictures"], ["toast", "pinned_pictures"]),
    "achievement_file": (["achievement_file.hpp"], ["test_achievement_file"], ["achievement_file"]),
    "achievements": (["achievements.hpp"], ["test_achievements"], ["achievements"]),
    "haptics": (["haptics.hpp"], ["test_haptics"], ["haptics"]),
    "controls": (["controls.hpp"], ["test_controls", "test_pinned_pictures"], ["controls", "pinned_pictures"]),
    "pads": (["pads.hpp"], ["test_pads"], ["pads"]),
    "sound": (["sound.hpp"], ["test_sound", "test_filter"], ["sound", "filter"]),
    # the shader chain needs OpenGL: its tests draw
    "gl_chain": (["gl_chain.hpp"], ["test_chain", "crt_shot"], ["chain_passes", "crt_shaders"]),
}

OPERATORS = [
    (" == ", " != "), (" != ", " == "), (" <= ", " < "), (" >= ", " > "), (" < ", " <= "), (" > ", " >= "),
    (" && ", " || "), (" || ", " && "), (" + ", " - "), (" - ", " + "), ("true", "false"), ("false", "true"),
]


def code_spans(line):
    """The positions of `line` that are code: not inside a string or character literal, not after `//`."""
    spans = []
    quote = None
    i = 0
    while i < len(line):
        c = line[i]
        if quote:
            if c == chr(92):
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif line.startswith("//", i):
            break
        else:
            spans.append(i)
        i += 1
    return set(spans)


def candidates(path):
    out = []
    with open(path, encoding="utf-8", newline="") as f:
        lines = f.read().split("\n")
    for n, line in enumerate(lines):
        stripped = line.strip()
        if not stripped or stripped.startswith(("//", "*", "/*", "#")) or "static_assert" in line:
            continue
        code = code_spans(line)
        for old, new in OPERATORS:
            for m in re.finditer(re.escape(old), line):
                if m.start() in code and (old not in ("true", "false") or re.fullmatch(r"\W|\Z", line[m.end():m.end() + 1] or " ")):
                    out.append((n, m.start(), old, new))
        for m in re.finditer(r"(?<![\w.])(\d+)(?![\w.])", line):
            if m.start() in code and not line[max(0, m.start() - 2):m.start()].lower().endswith("0x"):
                out.append((n, m.start(), m.group(1), str(int(m.group(1)) + 1)))
    return lines, out


def run(cmd, timeout):
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=timeout)


def main():
    per = 20
    only = None
    out_file = None
    args = sys.argv[1:]
    while args:
        a = args.pop(0)
        if a == "--per":
            per = int(args.pop(0))
        elif a == "--only":
            only = args.pop(0).split(",")
        elif a == "--out":
            out_file = args.pop(0)
    report = ["| module | file:line | change | line |", "|---|---|---|---|"]
    totals = {}
    started = time.time()
    for module, (headers, targets, tests) in MODULES.items():
        if only and module not in only:
            continue
        base = run(["cmake", "--build", "--preset", PRESET, "--target"] + targets, 900)
        if base.returncode != 0:
            print("%s: does not build as it is" % module)
            continue
        ok = run(["ctest", "--preset", PRESET, "-R", "^(" + "|".join(tests) + ")$"], 900)
        if ok.returncode != 0:
            print("%s: the tests do not pass as they are, skipped\n%s" % (module, ok.stdout[-400:]))
            continue
        pool = []
        for h in headers:
            path = os.path.join(APP, h)
            lines, c = candidates(path)
            pool += [(h, lines) + x for x in c]
        random.Random(module).shuffle(pool)
        viable = killed = 0
        survivors = []
        attempts = 0
        for h, lines, n, col, old, new in pool:
            if viable >= per or attempts >= 3 * per + 10:
                break
            attempts += 1
            path = os.path.join(APP, h)
            with open(path, encoding="utf-8", newline="") as f:
                original = f.read()
            mutated_lines = list(lines)
            mutated_lines[n] = lines[n][:col] + new + lines[n][col + len(old):]
            try:
                with open(path, "w", encoding="utf-8", newline="") as f:
                    f.write("\n".join(mutated_lines))
                built = run(["cmake", "--build", "--preset", PRESET, "--target"] + targets, 900)
                if built.returncode != 0:
                    continue  # the compiler refuses it: not a fault that can run
                viable += 1
                try:
                    tested = run(["ctest", "--preset", PRESET, "-R", "^(" + "|".join(tests) + ")$"], 300)
                    caught = tested.returncode != 0
                except subprocess.TimeoutExpired:
                    caught = True  # a change that makes a test hang is noticed
                if caught:
                    killed += 1
                else:
                    survivors.append((h, n + 1, old.strip(), new.strip(), lines[n].strip()))
            finally:
                with open(path, "w", encoding="utf-8", newline="") as f:
                    f.write(original)
        totals[module] = (viable, killed)
        print("%-18s %2d changes, %2d noticed, %2d not (%.0f min so far)" %
              (module, viable, killed, viable - killed, (time.time() - started) / 60), flush=True)
        for h, ln, old, new, text in survivors:
            report.append("| %s | %s:%d | `%s` to `%s` | `%s` |" % (module, h, ln, old, new, text.replace("|", chr(92) + "|")))
            print("   survivor: %s:%d  %s -> %s   %s" % (h, ln, old, new, text), flush=True)
    # build again as the sources are
    run(["cmake", "--build", "--preset", PRESET], 1800)
    total_v = sum(v for v, _ in totals.values())
    total_k = sum(k for _, k in totals.values())
    print("total: %d changes, %d noticed, %d not" % (total_v, total_k, total_v - total_k))
    if out_file:
        with open(out_file, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(report) + "\n\n" + "\n".join(
                "%s: %d changes, %d noticed" % (m, v, k) for m, (v, k) in totals.items()) + "\n")


if __name__ == "__main__":
    main()
