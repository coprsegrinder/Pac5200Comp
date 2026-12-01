#!/usr/bin/env python3
"""Stage 78, Step 56: ANTIC's DMA cycles per scan line, measured with Altirra, as a C++ table (`dma_patterns.inc`).

Altirra's `.dmamap` (with its ANTIC visualization on) prints, for each scan line of a frame, which of the 114 machine cycles ANTIC owns.
`tools/altirra_dma.py` records the maps of three frames of the game (title screen, maze, intermission); this tool takes from them the
cycles that depend on the kind of display-list line (the part of the screen fetches, without the player/missile, display-list and
refresh cycles that the shadow adds itself) and writes them as strings of 114 characters ('*' ANTIC owns the cycle).
Usage: python -I tools/gen_dma_patterns.py [--check]
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIR = os.path.join(ROOT, "analysis", "step56")
TARGET = os.path.join(ROOT, "src", "port", "hw", "src", "dma_patterns.inc")
REFRESH = {25 + 4 * k for k in range(9)}

# (name, map file, scan line, cycles of the base that are not part of the screen fetch)
KINDS = [
    ("kFetch40First", "dmamap_1000.txt", 32, range(0, 6)),     # mode 2 or 4 row, first line, no LMS
    ("kFetch40Next", "dmamap_1000.txt", 25, range(0, 6)),      # the other lines of the row
    ("kFetch20First", "dmamap_450.txt", 48, range(0, 6)),      # modes 6 and 7, first line, no LMS
    ("kFetch20Next", "dmamap_450.txt", 41, range(0, 6)),

]
# fine scrolling (a wider row): the processor's halting there is not ANTIC's DMA map shifted by a constant (odd HSCROL: as drawn; even: one
# cycle earlier or later), so it is inferred from the test cartridges `hscroll0` to `hscroll15` (`make_test_carts.py`): Altirra's DMA map
# `hs_<N>.txt` (`altirra_dma.py`) and the passes of `JMP *` of frame 900 `timing_hs<N>.log` (`capture_hscroll.py`). A pass of the jump takes
# three cycles the processor is not halted in; between two passes the cycles are halted except the two (preferably those the shifted map
# leaves free) the pass used.
WIDE = [("kFetchWideFirst", [32, 40]), ("kFetchWideFirstNoLms", [48]), ("kFetchWideNext", [33, 34, 35, 36, 37, 38, 39, 41, 42, 43, 44, 45, 46, 47, 49, 50, 51, 52, 53, 54, 55])]
BASE = 8  # the cycles before this are the player/missile, display-list and address fetches, added by the shadow


def passes(n):
    import re
    out = set()
    for text in open(os.path.join(DIR, "timing_hs%d.log" % n), errors="replace").read().split(chr(10)):
        m = re.match(r"T 8084 f=900 v=(\d+) h=(\d+)", text)
        if m:
            out.add(int(m.group(1)) * 114 + int(m.group(2)))
    return sorted(out)


def solve(events, lines, prior, count=2, segments=None):
    """The halted cycles shared by the scan lines `lines`: a mask in which every pass of the jump is where Altirra put it. Between two
    passes `a` and `b` of a line the cycle `a` and the cycle `b` are free and exactly two cycles between them are; where the passes
    leave a cycle open, the shifted map `prior` decides. Found by a search over the cycles, in order, that tries the prior first."""
    if segments is None:
        segments = []
        for ln in lines:
            at = [e % 114 for e in events if e // 114 == ln]
            segments += [(a, b) for a, b in zip(at, at[1:])]
    segments = sorted(set(segments))
    free_at = {c for a, b in segments for c in (a, b)}
    halted = list(prior)
    for c in free_at:
        halted[c] = False
    fixed = set(free_at)
    # cycles in a segment that are not forced free
    open_cycles = sorted({c for a, b in segments for c in range(a + 1, b)} - fixed)
    mask = list(halted)

    def feasible(upto):
        # every segment: free cycles decided so far (< upto) must not exceed 2 and must still be able to reach 2
        for a, b in segments:
            decided_free = sum(1 for c in range(a + 1, b) if (c < upto or c in fixed) and not mask[c])
            undecided = sum(1 for c in range(a + 1, b) if c >= upto and c not in fixed)
            if decided_free > count or decided_free + undecided < count:
                return False
        return True

    def search(k):
        if k == len(open_cycles):
            return True
        c = open_cycles[k]
        for value in (prior[c], not prior[c]):
            mask[c] = value
            if feasible(c + 1) and search(k + 1):
                return True
        mask[c] = prior[c]
        return False

    if not search(0):
        raise SystemExit("no mask reproduces the passes")
    return mask


def game_segments():
    """From the run of the game through the intermission (`timing_e.log`, the passes of its wait loop `LDA $4A / BNE`, six cycles the processor
    is not halted in each), the pairs of passes in the lines of the three rows with fine scrolling, by HSCROL and kind of line."""
    import collections
    import re
    writes = []
    for text in open(os.path.join(DIR, "hscrol_frames.txt")):
        m = re.match(r"HSCROL=(\d+) at frame (\d+) line (\d+)", text)
        writes.append((int(m.group(2)) * 262 + int(m.group(3)), int(m.group(1))))
    passes_of = collections.defaultdict(list)
    for text in open(os.path.join(DIR, "timing_e.log"), errors="replace"):
        m = re.match(r"T 72A9 f=(\d+) v=(\d+) h=(\d+)", text)
        if m:
            passes_of[int(m.group(1))].append(int(m.group(2)) * 114 + int(m.group(3)))
    found = collections.defaultdict(collections.Counter)
    for frame, events in passes_of.items():
        hscrol = None
        for when, value in writes:
            if when <= frame * 262 + 128:
                hscrol = value
        if hscrol is None:
            continue
        by_line = collections.defaultdict(list)
        for e in events:
            by_line[e // 114].append(e % 114)
        for line in range(128, 152):
            at = by_line.get(line, [])
            for a, b in zip(at, at[1:]):
                found[(hscrol, "first" if (line - 128) % 8 == 0 else "next")][(a, b)] += 1
    return {k: sorted(v) for k, v in found.items()}


def wide_masks():
    result = {name: [] for name, _ in WIDE}
    for n in range(16):
        own_of = {ln: [ch == "*" for ch in row] for ln, row in load("hs_%d.txt" % n).items()}
        events = passes(n)
        for name, lines in WIDE:
            own = own_of[lines[0]]
            # the shift of the map (the halting is the map one cycle earlier or later, or as drawn): the one with the fewest changes
            best = None
            for shift in (-1, 0, 1):
                prior = [own[c] if c < BASE else (BASE <= c + shift < 114 and own[c + shift]) for c in range(114)]
                mask = solve(events, lines, prior)
                changes = sum(1 for c in range(114) if mask[c] != prior[c])
                if best is None or changes < best[0]:
                    best = (changes, mask)
            result[name].append(best[1])
    # what the game itself did (HSCROL 0 to 3) overrides what the test cartridges did: their cycles differ by one in places
    game = game_segments()
    for (hscrol, kind), segments in sorted(game.items()):
        name = "kFetchWideFirst" if kind == "first" else "kFetchWideNext"
        prior = result[name][hscrol]
        result[name][hscrol] = solve(None, None, prior, 5, segments)
    return {name: ["".join("*" if c >= BASE and h else "." for c, h in enumerate(m)) for m in masks] for name, masks in result.items()}


def load(name):
    rows = {}
    for line in open(os.path.join(DIR, name), errors="replace").read().split(chr(10)):
        if "|" in line and ":" in line.split("|")[0]:
            a, b = line.split("|")[0].split(":", 1)
            try:
                rows[int(a.strip())] = b[1:115]
            except ValueError:
                pass
    return rows


def render():
    out = ["// Generated by tools/gen_dma_patterns.py from Altirra's DMA maps (Step 56): do not edit.",
           "// The cycles of a scan line that ANTIC's screen fetches own, by kind of line ('*': owned); the base cycles are added by the shadow."]
    cache = {}
    for name, fn, line, base in KINDS:
        rows = cache.setdefault(fn, load(fn))
        p = rows[line]
        assert len(p) == 114, (fn, line, len(p))
        cells = ["*" if (p[i] == "*" and i not in base and i not in REFRESH) else "." for i in range(114)]
        out.append('const char *const %s =\n    "%s";' % (name, "".join(cells)))
    for name, masks in wide_masks().items():
        out.append("const char *const %s[16] = {" % name)
        out.extend('    "%s",' % m for m in masks)
        out.append("};")
    return chr(10).join(out) + chr(10)


def main(argv):
    text = render()
    if "--check" in argv:
        have = open(TARGET, encoding="utf-8", newline="").read().replace(chr(13) + chr(10), chr(10)) if os.path.exists(TARGET) else ""
        ok = "".join(have.split()) == "".join(text.split())
        print("PASS the committed dma_patterns.inc equals the generated one" if ok else "FAIL dma_patterns.inc differs from the measured maps")
        return 0 if ok else 1
    open(TARGET, "w", encoding="utf-8", newline=chr(10)).write(text)
    print("dma_patterns.inc written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
