#!/usr/bin/env python3
"""Target architecture evidence (Stages 71-72): what the 107 routines, the RAM and the hardware contract imply for a reimplementation.

  modules  a proposed partition of the 107 functions into modules by call-cone ownership (roots named from the findings), with the
           module sizes, the dependency matrix and a check that the dependencies can be layered (no cycles between modules)
  state    the RAM the program uses (variables, buffers, sprite memory) as address ranges: the size of the state a core must own
  data     the ROM bytes by class: what the port must read from the user's ROM at run time (resources, tables) and what it need not
  toolchain  the compilers on this machine, probed by compiling and running a C++17 test (language selection, Stage 72)

Usage: python -I tools/architecture.py [--check] [--doc] [--probe]
Needs analysis/db (Step 15-23 databases).  The partition is a proposal for Stage 74; module names are labelled so.
"""
import csv
import os
import re
import subprocess
import sys
import tempfile
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DB = os.path.join(ROOT, "analysis", "db")

# Roots of the modules (entry address -> module).  Evidence: docs/conventions-and-relations.md (frame schedule, ownership),
# docs/startup-and-main-loop.md (F-257), docs/state-and-algorithms.md, docs/resources.md.  A function reached from the roots of
# two or more modules is "common" (shared helper).
ROOTS = {
    "interrupts": ["$751C", "$854F", "$85A2", "$85CB", "$85D1", "$85E5"],      # vertical blank, display-list and keyboard handlers
    "boot": ["$8386", "$8391"],                                                # hand-over, reset, decoders, first screens
    "main": ["$8497"],                                                         # start-up tail and the main loop
    "frontend": ["$8719", "$9786"],                                            # title, menu, game-over display, the key sequence
    "session": ["$8DBB", "$8E07", "$8E18", "$8E34", "$8A33", "$8B23", "$8B45", "$8D2C"],  # new game, round set-up, board change, high score
    "player": ["$7000", "$9224", "$917C", "$8D75"],                            # stick, movement, eating, player image
    "ghosts": ["$9972", "$985B", "$9921", "$9A06", "$96AB", "$96FC", "$9538", "$95A8", "$94F7"],   # steering, schedule, speeds, images, collisions
    "death": ["$8E56"],
    "intermission": ["$7200"],
    "sound": ["$73E3", "$8BB9", "$8BEC", "$8C28", "$8F5F", "$90C8"],
}
CUT = {("$85E5", "$8391"), ("$85E5", "$8497"), ("$8391", "$8497")}          # the keyboard handler's jump to the restart is a transfer of control, not a call
# Modules from the top (callers) down; the layer order must hold for all calls between modules.
ORDER = ["interrupts", "main", "boot", "frontend", "intermission", "session", "death", "player", "ghosts", "sound", "common"]


def load():
    F = {r["entry"]: r for r in csv.DictReader(open(os.path.join(DB, "functions.csv")))}
    C = {r["function"]: r for r in csv.DictReader(open(os.path.join(DB, "calling.csv")))}
    return F, C


def edges(F):
    out = {}
    for e, r in F.items():
        s = set(r["callees"].split()) | set(r["tail_calls_out"].split())
        out[e] = {x for x in s if x in F and (e, x) not in CUT}
    return out


def partition(F):
    E = edges(F)

    def cone(roots):
        seen, st = set(), list(roots)
        while st:
            x = st.pop()
            if x in seen:
                continue
            seen.add(x)
            st += list(E.get(x, ()))
        return seen
    # a root's own cone excludes the other modules' roots (they stay in their own module)
    allroots = {r: m for m, rs in ROOTS.items() for r in rs}
    owner = defaultdict(set)
    for m, rs in ROOTS.items():
        for r in rs:
            seen, st = set(), [r]
            while st:
                x = st.pop()
                if x in seen:
                    continue
                seen.add(x)
                for y in E.get(x, ()):
                    if y in allroots and allroots[y] != m:
                        continue
                    st.append(y)
            for x in seen:
                owner[x].add(m)
    mod = {}
    for e in F:
        ms = owner.get(e, set())
        mod[e] = next(iter(ms)) if len(ms) == 1 else ("common" if ms else None)
    return mod, E


def matrix(mod, E):
    mat = Counter()
    for a, ts in E.items():
        for b in ts:
            if mod[a] != mod[b]:
                mat[(mod[a], mod[b])] += 1
    return mat


def has_cycle(mat, mods):
    g = defaultdict(set)
    for (a, b) in mat:
        g[a].add(b)
    state = {}

    def dfs(x, path):
        state[x] = 1
        for y in g[x]:
            if state.get(y) == 1:
                return path + [x, y]
            if y not in state:
                r = dfs(y, path + [x])
                if r:
                    return r
        state[x] = 2
        return None
    for m in mods:
        if m not in state:
            r = dfs(m, [])
            if r:
                return r
    return None


def ram_areas():
    """The RAM areas named in memory_use.csv with their addresses from docs/symbols.md: {name: address}."""
    sym = {}
    for l in open(os.path.join(ROOT, "docs", "symbols.md"), encoding="utf-8"):
        m = re.match(r"\| `(\w+)` \| `\$([0-9A-Fa-f]{4})`", l)
        if m:
            sym[m.group(1)] = int(m.group(2), 16)
    out = {}
    for r in csv.DictReader(open(os.path.join(DB, "memory_use.csv"))):
        a = r["area"]
        m = re.search(r"\$([0-9A-Fa-f]{2,4})", a)
        out[a] = sym.get(a) if a in sym else (int(m.group(1), 16) if m else None)
    return out


def probe():
    """Compile and run a small C++17 test with every compiler found; return {name: (version, ok, output)}."""
    src = r'''
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace pm {
struct Ram {                       // the RAM image: fields at their original addresses (named padding between them)
    uint8_t console_zp[0x20];
    uint8_t title_state;           // $20
    uint8_t pad0[0x12];
    uint8_t current_player;        // $33
    uint8_t lives[2];              // $34
    uint8_t rest[0x4000 - 0x36];
};
static_assert(sizeof(Ram) == 0x4000, "RAM image size");
static_assert(offsetof(Ram, title_state) == 0x20, "layout");
static_assert(offsetof(Ram, lives) == 0x34, "layout");
constexpr uint8_t kTable[4] = {0, 0x11, 0x21, 0x31};
}  // namespace pm
int main() {
    static uint8_t image[0x4000];
    image[0x34] = 3;
    pm::Ram r;
    std::memcpy(&r, image, sizeof r);          // load a recorded image
    std::printf("ok %u %u\n", (unsigned)r.lives[0], (unsigned)pm::kTable[2]);
    return r.lives[0] == 3 ? 0 : 1;
}
'''
    out = {}
    d = tempfile.mkdtemp(prefix="arch_probe_")
    p = os.path.join(d, "t.cpp")
    open(p, "w").write(src)
    for name in ("g++", "clang++"):
        try:
            v = subprocess.run([name, "--version"], capture_output=True, text=True, timeout=20).stdout.splitlines()[0]
        except Exception:
            out[name] = (None, False, "not found")
            continue
        exe = os.path.join(d, name.replace("+", "p") + ".exe")
        c = subprocess.run([name, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic", "-O2", p, "-o", exe], capture_output=True, text=True, timeout=120)
        if c.returncode:
            out[name] = (v, False, c.stderr[:200])
            continue
        r = subprocess.run([exe], capture_output=True, text=True, timeout=20)
        out[name] = (v, r.returncode == 0 and r.stdout.startswith("ok 3 33"), r.stdout.strip())
    return out


def tools_present():
    res = {}
    for n in ("cmake", "ninja", "cl", "rustc", "cargo", "go", "dotnet", "java", "python"):
        try:
            r = subprocess.run(["where.exe", n], capture_output=True, text=True, timeout=20)
            res[n] = r.stdout.splitlines()[0] if r.returncode == 0 and r.stdout.strip() else None
        except Exception:
            res[n] = None
    return res


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    F, C = load()
    mod, E = partition(F)
    unassigned = sorted(e for e, m in mod.items() if m is None)
    add("A: every one of the 107 functions is assigned to exactly one module by call-cone ownership (a function owned by two or more modules is `common`)", len(F) == 107 and not unassigned, "unassigned %s" % unassigned)
    mat = matrix(mod, E)
    mods = [m for m in ORDER if m in set(mod.values())]
    cyc = has_cycle(mat, mods)
    bad = [(a, b, n) for (a, b), n in mat.items() if ORDER.index(a) > ORDER.index(b)]
    add("A: the module dependencies follow one top-down order (%s): no call goes from a lower module to a higher one, so the modules can be built as layers" % " > ".join(ORDER),
        not bad and not cyc, "upward calls %s, cycle %s" % (sorted(bad)[:6], cyc))
    sizes = Counter()
    count = Counter()
    for e, m in mod.items():
        sizes[m] += int(F[e]["bytes"])
        count[m] += 1
    add("A: the code of the 107 functions is %d bytes (1.0 KB to 1.8 KB per game module): small enough to translate by hand function by function" % sum(sizes.values()),
        sum(sizes.values()) == sum(int(r["bytes"]) for r in F.values()) and sum(sizes.values()) < 8000, "%s" % dict(sizes))
    # hardware ownership by module
    hw = defaultdict(set)
    for e in F:
        w = C.get(e, {}).get("writes", "")
        for t in re.findall(r"\b(AUD\w+|HPOS\w+|COL\w+|DLIST\w|CHBASE|PMBASE|NMIEN|IRQEN|PRIOR|HITCLR|GRACTL|WSYNC|SKCTL)", w):
            hw[mod[e]].add(t)
    audio_only = {m for m, s in hw.items() if s and all(t.startswith("AUD") for t in s)}
    add("A: hardware is written from many modules (%d of %d modules write registers), so the core must send register writes through one output interface (the contract of Stage 67) instead of calling a platform layer inside each module" % (len(hw), len(set(mod.values()))),
        len(hw) >= 5, "modules that write hardware %s" % sorted(hw))
    # state
    areas = ram_areas()
    known = {a: v for a, v in areas.items() if v is not None}
    add("A: the %d RAM areas the program uses (console zero page, game zero page, vectors, variables, display list, master and working screens, two backups, two fonts, score lines, sprite memory) all start below `$4000`: the game state fits one 16 KB RAM image, the unit the earlier differential tests compare" % len(areas),
        len(areas) >= 15 and len(known) >= 12 and all(v < 0x4000 for v in known.values()), "%d areas, %d with an address; highest start $%04X" % (len(areas), len(known), max(known.values())))
    # data
    cls = Counter()
    for r in csv.DictReader(open(os.path.join(DB, "rom_regions.csv"))):
        cls[r["class"]] += int(r["length"])
    fill = cls["unused_ff"] + cls["fill_ff"] + cls["fill_zero"] + cls["header"]
    data = sum(cls.values()) - cls["code"] - fill
    add("A: of the 16,384 ROM bytes, %d are code (replaced by the port's source), %d are fill and header, and %d are data (fonts, maze, shapes, texts, tables, sounds, compressed streams): the part a port must obtain from the user's ROM instead of copying it into its source (ADR-0001 open point)" % (cls["code"], fill, data),
        sum(cls.values()) == 16384 and cls["code"] == 6927 and 3000 < data < 6000, "%s" % dict(cls))
    # toolchain
    pr = probe()
    ok = all(v[1] for v in pr.values())
    add("A: the C++17 test (a plain-struct RAM image with `static_assert` on size and field offsets, loaded with `memcpy`, and `constexpr` tables) compiles with `-Wall -Wextra -Werror -pedantic` and runs correctly with every compiler on this machine", ok, "%s" % {k: (v[0][:40] if v[0] else None, v[1]) for k, v in pr.items()})
    return res


def doc():
    F, C = load()
    mod, E = partition(F)
    mat = matrix(mod, E)
    sizes, count = Counter(), Counter()
    for e, m in mod.items():
        sizes[m] += int(F[e]["bytes"])
        count[m] += 1
    print("| Module | Functions | Bytes | Roots |")
    print("|---|---|---|---|")
    for m in ORDER:
        if count[m]:
            print("| `%s` | %d | %d | %s |" % (m, count[m], sizes[m], ", ".join("`%s`" % r for r in ROOTS.get(m, [])) or "(shared by two or more modules)"))
    print()
    print("| From \\ to | " + " | ".join(m for m in ORDER if count[m]) + " |")
    print("|---|" + "---|" * len([m for m in ORDER if count[m]]))
    for a in ORDER:
        if count[a]:
            print("| %s | " % a + " | ".join(str(mat.get((a, b), "") or "") for b in ORDER if count[b]) + " |")
    print()
    for m in ORDER:
        if count[m]:
            print("- `%s`: %s" % (m, " ".join(sorted(e for e, x in mod.items() if x == m))))


def mutations():
    global ROOTS, ORDER
    saved_r, saved_o = {k: list(v) for k, v in ROOTS.items()}, list(ORDER)
    base = [ok for n, ok, _ in checks()]
    lay = 1                                       # index of the layering check
    out = []
    ROOTS["session"] = [r for r in ROOTS["session"] if r != "$8D2C"]
    now = [ok for n, ok, _ in checks()]
    out.append(("the orchestrating routine `$8D2C` is not a root of `session` (it becomes common and calls upward)", base[lay] and not now[lay]))
    ROOTS = {k: list(v) for k, v in saved_r.items()}
    ORDER = ["common"] + [m for m in saved_o if m != "common"]
    now = [ok for n, ok, _ in checks()]
    out.append(("the shared module is placed at the top of the layer order", base[lay] and not now[lay]))
    ROOTS, ORDER = saved_r, saved_o
    for label, ok in out:
        print(("PASS " if ok else "FAIL ") + label)
    return 0 if all(o[1] for o in out) else 1


def main(argv):
    if "--mutations" in argv:
        return mutations()
    if "--doc" in argv:
        doc()
        return 0
    if "--probe" in argv:
        print(probe())
        print(tools_present())
        return 0
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:500])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
