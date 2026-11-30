#!/usr/bin/env python3
"""Output processing reconstruction (Stage 64): display lists, the raster timeline, the sprite memory.

  1. display lists: the three lists decoded (lines, display-list interrupts, screen memory) and checked against the machine
  2. raster      : the vertical position of every display-list interrupt predicted from the decoded list equals the observed one
  3. sprites     : the player/missile memory of recorded states against the object positions and the ROM shape tables
(The hardware writes of a whole pass and of the vertical-blank and display-list handlers are checked by tools/replay.py.)

Usage: python -I tools/outputproc.py [--check] [--mutations] [--doc]
Runs: `python -I tools/dynamic.py raster` (needs Altirra); the RAM images of Steps 28-31 in analysis/.
"""
import glob
import os
import re
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import annotations as A  # noqa: E402
import antic  # noqa: E402
import breakpoints as B  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "analysis")
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
off = B.off
LISTS = {"blank": 0x865F, "title": 0x9EDF, "maze": 0x9F01}
TOP = 8                                    # the first scan line of the display (ANTIC vertical position)
DLI_LO, DLI_HI = 0x854F, 0x85CB            # the display-list handlers $854F (maze) and $85A2 (title)


def rd(a):
    return ROM[off(a)]


def area_name(a):
    for b, n, nm, _ in A.RAM_AREAS:
        if b <= a < b + n:
            return nm
    return None


def predicted_vpos(addr):
    """Vertical position of the first write of each display-list interrupt: the last scan line of the flagged entry."""
    ent, lines, dli, end = antic.decode(rd, addr)
    out, cum = [], 0
    for a, kind, txt, h, d in ent:
        cum += h
        if d:
            out.append(TOP + cum - 1)
    return out


def raster_rows():
    rows = []
    p = os.path.join(D, "step29", "raster", "log.txt")
    for l in open(p, errors="replace"):
        q = l.split()
        if len(q) >= 6 and q[0] == "R":
            rows.append((int(q[4]), int(q[5]), int(q[1], 16), int(q[2], 16), int(q[3], 16)))
    return rows


def dli_starts(rows, frames):
    """frame -> vertical positions of the first write of each display-list handler run (by writes at pcs inside the handlers)."""
    by = defaultdict(list)
    for f, v, a, val, pc in rows:
        if f in frames and DLI_LO <= pc < DLI_HI and pc not in (0x85D1,):
            by[f].append(v)
    out = {}
    for f, vs in by.items():
        cl = []
        for v in vs:
            if not cl or v - cl[-1][-1] > 2:
                cl.append([v])
            else:
                cl[-1].append(v)
        out[f] = [c[0] for c in cl]
    return out


def images():
    out = []
    for f in sorted(glob.glob(os.path.join(D, "step29", "*", "ram.bin"))) + sorted(glob.glob(os.path.join(D, "step28", "snap*", "ram.bin"))):
        d = open(f, "rb").read()
        rel = os.path.relpath(f, D)
        # runs of the injection artefact (F-223) and the images taken before the first pass are not game states
        if len(d) == 16384 and not any(k in rel for k in ("det_plain", "det_nowatch", "t30_plain", "init1", "init2")):
            out.append((rel, d))
    return out


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    info = {}
    for nm, a in LISTS.items():
        ent, lines, dli, end = antic.decode(rd, a)
        info[nm] = (ent, lines, dli, end)
    add("O: the display lists decode: blank list 24 lines, title list 216 lines with 5 display-list interrupts, maze list 224 lines with 4", [(info[n][1], info[n][2]) for n in ("blank", "title", "maze")] == [(24, 0), (216, 5), (224, 4)] and all(info[n][1] <= 240 for n in info),
        "%s" % {n: (info[n][1], info[n][2]) for n in info})
    lms = [(e[2], int(re.search(r"\$([0-9A-F]{4})", e[2]).group(1), 16)) for n in ("title", "maze") for e in info[n][0] if e[1] == "mode" and "screen at" in e[2]]
    bad = [(t, hex(a)) for t, a in lms if area_name(a) is None]
    add("O: every screen address (LMS) of the title and maze lists lies in a named RAM area", lms and not bad, "%d addresses, outside %s" % (len(lms), bad))
    # the interrupt counts against the machine: DliStep ($20) at a vertical-blank entry is the number of display-list interrupts of the frame
    seen = defaultdict(set)
    for path, d in images():
        sd = d[5] | d[6] << 8
        for nm in ("title", "maze"):
            if sd in (LISTS[nm],):
                seen[nm].add(d[0x20])
    add("O: the number of display-list interrupts of a frame observed in RAM (`DliStep` at the vertical-blank entry) equals the flags in the decoded list (title 5, maze 4)",
        seen["title"] == {5} and seen["maze"] == {4}, "title %s, maze %s over %d images" % (sorted(seen["title"]), sorted(seen["maze"]), len(images())))
    if os.path.exists(os.path.join(D, "step29", "raster", "log.txt")):
        rows = raster_rows()
        title_f = set(range(270, 690))
        play_f = set(range(970, 1105))
        starts = dli_starts(rows, title_f | play_f)
        pt, pm = predicted_vpos(LISTS["title"]), predicted_vpos(LISTS["maze"])
        # the first display-list entry of the title list after the 8 blank lines; the handler of the maze list runs in play only
        def fits(obs, pred):
            return len(obs) == len(pred) and all(p <= o <= p + 1 for o, p in zip(obs, pred))
        bt = [f for f in title_f if f in starts and not fits(starts[f], pt)]
        bm = [f for f in play_f if f in starts and not fits(starts[f], pm)]
        n_t = sum(1 for f in title_f if f in starts)
        n_m = sum(1 for f in play_f if f in starts)
        lists_m = Counter(tuple(starts[f]) for f in play_f if f in starts)
        lists_t = Counter(tuple(starts[f]) for f in title_f if f in starts)
        add("O: the vertical position of every display-list interrupt predicted from the decoded list (8 + lines up to the flagged entry - 1) equals the observed first write of its handler (within one line: the interrupt latency), in every title and play frame; the title positions are the same in every frame, the maze positions vary by at most one line with the interrupted instruction",
            n_t > 300 and n_m > 100 and not bt and not bm and len(lists_t) == 1,
            "title predicted %s observed %s in %d frames, maze predicted %s observed %s in %d frames" % (pt, dict(lists_t), n_t, pm, dict(lists_m), n_m))
    # sprites
    obs = defaultdict(Counter)
    shapes = set()
    for path, d in images():
        if d[0x21] != 0 or d[0x4B] == 0:
            continue
        for i, base in enumerate((0x2400, 0x2500, 0x2600, 0x2700)):
            seg = d[base:base + 256]
            nz = [k for k, b in enumerate(seg) if b]
            if nz and len(nz) <= 12:
                obs[i][(nz[0] - d[0x63 + i], nz[-1] - nz[0] + 1)] += 1
        seg = d[0x2300:0x2400]
        nz = [k for k, b in enumerate(seg) if b]
        if nz and len(nz) <= 12:
            obs[4][(nz[0] - d[0x67], nz[-1] - nz[0] + 1)] += 1
            shapes.add(bytes(seg[nz[0]:nz[-1] + 1]))
    ok = True
    parts = []
    for i in range(5):
        c = obs[i]
        tot = sum(c.values())
        main = c.most_common(1)[0] if c else None
        parts.append("%s: %s of %d" % ("ghost %d" % i if i < 4 else "player", main, tot))
        want = (2, 11) if i < 4 else (3, 10)
        near = sum(n for (o, h), n in c.items() if h == want[1] and want[0] - 2 <= o <= want[0] + 1)
        ok = ok and tot >= 8 and near >= 0.8 * tot
    add("O: in the recorded game states the sprite memory holds each ghost as 11 rows starting 2 rows below its ActorY and the player as 10 rows (the four missiles) starting 3 rows below, within the one-frame lag of a moving object (at least 80%)", ok, "; ".join(parts))
    inrom = [s for s in shapes if ROM.find(s) >= 0]
    add("O: the player's missile image in every recorded state is one of the 10-byte frames stored in the ROM", shapes and len(inrom) == len(shapes), "%d distinct images, %d found in the ROM (first at $%04X)" % (len(shapes), len(inrom), 0x6000 + ROM.find(inrom[0]) if inrom else 0))
    return res


def main(argv):
    if "--doc" in argv:
        for nm in ("blank", "title", "maze"):
            ent, lines, dli, end = antic.decode(rd, LISTS[nm])
            print("**%s list `$%04X`** (%d lines, %d display-list interrupts)\n" % (nm, LISTS[nm], lines, dli))
            print("| Address | Entry | Lines | DLI |")
            print("|---|---|---|---|")
            for a, kind, txt, h, d in ent:
                print("| `$%04X` | %s | %d | %s |" % (a, txt, h, "yes" if d else ""))
            print()
        return 0
    if "--raster" in argv:
        rows = raster_rows()
        for title, fr in (("title screen, frame 300", 300), ("play, frame 1100", 1100)):
            print("**%s**" % title)
            print()
            print("| Vertical position | Register | Value | Written by |")
            print("|---|---|---|---|")
            for f, v, a, val, pc in rows:
                if f == fr and 0x4000 <= pc < 0xC000:
                    nm = A.hw_name(a, True) or "$%04X" % a
                    print("| %d | %s | `$%02X` | `$%04X` |" % (v, nm, val, pc))
            print()
        return 0
    if "--mutations" in argv:
        out = []
        global ROM
        saved = ROM
        base = {n: ok for n, ok, _ in checks()}

        def lost(label, want):
            now = {n: ok for n, ok, _ in checks()}
            l = [n for n in base if base[n] and not now.get(n, True) and want in n]
            out.append((label, bool(l), l[0][:70] if l else "NOT DETECTED"))
        rom = bytearray(ROM)
        rom[off(0x9EE5)] ^= 0x80                      # the DLI flag of the first mode-6 line of the title list
        ROM = bytes(rom)
        lost("a display-list interrupt flag of the title list is cleared", "display lists decode")
        ROM = saved
        rom = bytearray(ROM)
        rom[off(0x9EE8)] ^= 0x01                      # mode 7 -> mode 6: the line height changes, the positions move
        ROM = bytes(rom)
        lost("a mode of the title list is changed (line heights, raster positions)", "display lists decode")
        ROM = saved
        for label, ok, why in out:
            print(("PASS " if ok else "FAIL ") + label + " :: " + why)
        return 0 if all(o[1] for o in out) else 1
    fail = 0
    for n, ok, t in checks():
        print(("PASS " if ok else "FAIL ") + n + " :: " + t[:420])
        fail += not ok
    print("RESULT:", "PASS" if not fail else "FAIL (%d)" % fail)
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
