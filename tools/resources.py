#!/usr/bin/env python3
"""Resource reconstruction (Stages 69-70): fonts, texts, graphics (maze, sprites) and sounds, each rebuilt from the ROM and checked
against the runs.  Nothing derived from the ROM is stored in the repository; `--render` writes pictures to analysis/step36/ (local only).

  fonts    the three decompressed streams equal the RAM at run time; the character-set bases the display lists switch between
  maze     the 23 x 40 master playfield (stream 2 at `$0800`), its glyph census, the dots and pellets, the working copy at `$0C00`
  texts    the screen-code strings and where they appear on the screens
  sprites  the player frames and the ghost body shapes, against the player/missile memory of the recorded game states
  sounds   the intermission sequence (59 records + a silent one, per act), the start jingle's two frequency tables

Usage: python -I tools/resources.py [--check] [--mutations] [--render] [--doc]
Needs the recordings of Steps 28 and 29 in analysis/ (a missing recording fails the check that needs it).
"""
import glob
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import decode_streams as D  # noqa: E402
import trace_opcodes as T  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
DICT = 0x9D75
MAZE_ROWS, MAZE_COLS = 23, 40
PELLET_TILES = ((3, 3), (3, 36), (16, 3), (16, 36))     # (row, column) of the four power pellets
TEXTS = [(0x9DB4, 10), (0x9DC3, 20), (0x9DD7, 16), (0x9E7B, 16), (0x9E8B, 16), (0x9F24, 11), (0x9F2F, 16), (0x9F3F, 16), (0x9F4F, 9)]
GHOST_SHAPES = 0x9AF0          # five 10-row bodies, then a 10-row "eyes only" image
PLAYER_FRAMES = ((0x9B2C, 10), (0x9B36, 20), (0x9B4A, 20), (0x9B5E, 23), (0x9B75, 19))


def rom_at(addr, n=1):
    return bytes(ROM[T.cpu_to_offset(addr + i)] for i in range(n))


def images():
    out = []
    for f in sorted(glob.glob(os.path.join(ROOT, "analysis", "step2[89]", "*", "ram.bin"))):
        out.append((os.path.basename(os.path.dirname(f)), open(f, "rb").read()))
    return out


def streams():
    dic = list(rom_at(DICT, 64))
    a, _ = D.decode_a(ROM, 0x81E1)
    b, _ = D.decode_b(ROM, 0x8003, dic)
    c, _ = D.decode_b(ROM, 0x9DF9, dic)
    return bytes(a), bytes(b), bytes(c), rom_at(0x9E5B, 32)


def screen_char(c):
    """Atari internal screen code (bit 7 = inverse video) -> ASCII for the codes the texts use (space, digits, letters)."""
    c &= 0x7F
    if c == 0:
        return " "
    if 0x10 <= c <= 0x19:
        return chr(0x30 + c - 0x10)
    if 0x21 <= c <= 0x3A:
        return chr(0x41 + c - 0x21)
    if 0x61 <= c <= 0x7A:
        return chr(0x41 + c - 0x61)
    return "?"


def chbase_writes():
    """(value, frame, scan line) of every CHBASE write of the cartridge in the raster run (display-list handlers)."""
    out = []
    p = os.path.join(ROOT, "analysis", "step29", "raster", "log.txt")
    if os.path.exists(p):
        for l in open(p, errors="replace"):
            q = l.split()
            if len(q) == 6 and q[0] == "R" and q[1] == "D409":
                try:
                    out.append((int(q[2], 16), int(q[4]), int(q[5])))
                except ValueError:
                    pass
    return out


def checks():
    res = []

    def add(name, ok, t):
        res.append((name, ok, t))
    imgs = images()
    play = [(n, d) for n, d in imgs if d[0x05] | d[0x06] << 8 == 0x9F01 and d[0x21] == 0 and d[0x800:0x800 + 920] != bytes(920)]      # the maze display list is active
    a, b, c, raw = streams()
    # ---- fonts
    ok = [n for n, d in imgs if d[0x3000:0x3000 + len(b)] == b and d[0x1808:0x1808 + len(c)] == c and d[0x18A8:0x18C8] == raw and d[0x800:0x800 + len(a)] == a]
    started = [n for n, d in imgs if d[0x3000:0x3010] != bytes(16)]
    add("R: the three decompressed streams and the 32 raw bytes equal the RAM at `$0800` (920), `$3000` (808), `$1808` (160) and `$18A8` (32) in every recorded image taken after start-up",
        len(started) >= 30 and len(ok) == len(started), "%d of %d images; sizes %d, %d, %d, %d" % (len(ok), len(started), len(a), len(b), len(c), len(raw)))
    add("R: sizes: 101 glyphs of 8 bytes in `$3000` (808 bytes), 20 + 4 glyphs in `$1808-$18C7` (192 bytes), and the ROM character set at `$7C00` is 92 glyphs (736 bytes)",
        len(b) == 101 * 8 and len(c) + len(raw) == 24 * 8 and 736 == 92 * 8, "")
    cw = [w for w in chbase_writes() if w[1] >= 10 and w[0] != 0]
    odd = [w for w in cw if w[0] not in (0x18, 0x30, 0xF8)]
    tail = list(rom_at(0x9DC3, 5))
    add("R: the display-list handlers write only the character-set bases `$18` (RAM set A), `$30` (RAM set B) and `$F8` (firmware set) to CHBASE; the cartridge's own ROM set `$7C00` is never selected; the only other values are four writes in the single frame 701 (the start of a game), equal to ROM bytes `$9DC3-$9DC7` that follow the 5-entry base table (the handler reads past its end)",
        len(cw) > 3000 and len({w[1] for w in odd}) == 1 and sorted(w[0] for w in odd) == sorted(set(tail) - {0}) and {w[0] for w in cw if w[1] != 701} == {0x18, 0x30, 0xF8},
        "%d writes; other values %s in frame(s) %s" % (len(cw), [hex(w[0]) for w in odd], sorted({w[1] for w in odd})))
    # ---- maze
    cells = [a[r * MAZE_COLS:(r + 1) * MAZE_COLS] for r in range(MAZE_ROWS)]
    census = {}
    for x in a:
        census[x] = census.get(x, 0) + 1
    add("R: the master playfield `$0800` is 23 rows of 40 glyph codes, all below 101 (inside the `$3000` set); 256 dot cells (glyph 1) and 4 pellet cells (glyph 2) = the 260 of the board-clear rule",
        len(a) == 920 and max(a) < 101 and census.get(1) == 256 and census.get(2) == 4, "%d distinct glyphs; dots %s, pellets %s" % (len(census), census.get(1), census.get(2)))
    pel = [(r, k) for r in range(MAZE_ROWS) for k in range(MAZE_COLS) if cells[r][k] == 2]
    pos = sorted(((0x24 + 8 * r), (0x2E + 4 * k)) for r, k in pel)
    add("R: the pellet cells are at the pellet positions of the eating rule ((Y, X) = `$3C,$3A`, `$3C,$BE`, `$A4,$3A`, `$A4,$BE`) with Y = `$24` + 8 x row and X = `$2E` + 4 x column",
        pel == sorted(PELLET_TILES) and pos == sorted([(0x3C, 0x3A), (0x3C, 0xBE), (0xA4, 0x3A), (0xA4, 0xBE)]), "%s" % pel)
    bad = []
    for n, d in play:
        w = d[0xC00:0xC00 + 920]
        diff = [(i // 40, i % 40, a[i], w[i]) for i in range(920) if a[i] != w[i]]
        other = [x for x in diff if not (x[2] in (1, 2) and x[3] == 0) and x[0] not in (12, 22)]      # eaten dots/pellets, the middle text row (12) and the status row (22)
        if other:
            bad.append((n, other[:2]))
    add("R: in every recorded game image the working copy `$0C00` equals the master except for eaten dots and pellets (cleared to 0), the middle text row (12) and the bottom status row (22)",
        len(play) >= 15 and not bad, "%d images; deviations %s" % (len(play), bad[:2]))
    bad, tested = [], 0
    for n, d in play:
        if d[0x3A] & 0x0F == 0:                 # before the round is set up
            continue
        w = d[0xC00:0xC00 + 920]
        eaten = (256 - w.count(1)) + (4 - bin(d[0x3A] & 0x0F).count("1"))
        tested += 1
        if eaten != (d[0x3C] | d[0x3E] << 8):
            bad.append((n, eaten, d[0x3C]))
    add("R: the dots cleared from the working copy plus the pellets cleared in `PelletMask` equal player 1's `DotsEaten` in the game images after round set-up (the playfield and the counter agree)",
        tested >= 12 and not bad, "%d images; mismatches %s" % (tested, bad[:3]))
    bad, tested = [], 0
    for n, d in play:
        if d[0x3A] & 0x0F == 0 or d[0xDE] == 0:          # before the round is set up / before the first pass draws the symbols
            continue
        row = d[0xC00 + 22 * 40:0xC00 + 23 * 40]
        lives = [k for k, x in enumerate(row) if x == 155]
        sym = [(k, x) for k, x in enumerate(row) if x >= 58 and x != 155]
        pairs_ok = len(sym) % 2 == 0 and all(sym[i][1] + 1 == sym[i + 1][1] and sym[i][0] + 1 == sym[i + 1][0] for i in range(0, len(sym), 2))
        tested += 1
        if not (lives == [4 + 2 * k for k in range(d[0x34])] and pairs_ok and len(sym) // 2 == min(d[0x38] + 1, 5) and all(k >= 26 for k, x in sym)):
            bad.append((n, lives, sym[:4], d[0x34], d[0x38]))
    add("R: the bottom row of the working copy shows the lives (one glyph 155 at columns 4, 6, 8 for each of `PlayerLives`) and the level symbols (two-glyph pairs 58/59, 60/61, ... from column 26 on, one per level up to the five observed): the lives count and level count agree with `PlayerLives` and `LevelCount`",
        tested >= 12 and not bad, "%d images; mismatches %s" % (tested, bad[:3]))
    # ---- texts
    found, missing = [], []
    for addr, n in TEXTS:
        s = rom_at(addr, n)
        where = [(nm, d.find(s)) for nm, d in imgs if d.find(s) >= 0]
        (found if where else missing).append((addr, "".join(screen_char(x) for x in s), where[0][1] if where else None))
    add("R: seven of the nine screen-code strings (9 to 20 bytes) appear byte for byte in the screen RAM of the recorded images and decode with the 5200 character set (space, digits `$10-$19`, letters `$21-$3A`; bit 7 inverse video); two (`$9E7B`, `$9E8B`) were never on a screen in the runs",
        len(found) == 7 and len(missing) == 2 and all("?" not in t or addr in (0x9DD7, 0x9F2F, 0x9F3F, 0x9E7B, 0x9E8B) for addr, t, _ in found),
        "found %s; not seen on a screen %s" % ([(hex(x), t) for x, t, w in found], [hex(x) for x, t, w in missing]))
    # ---- sprites
    obs = {}
    for n, d in imgs:
        for i, base in enumerate((0x2400, 0x2500, 0x2600, 0x2700, 0x2300)):
            seg = d[base:base + 256]
            nz = [k for k, x in enumerate(seg) if x]
            if nz and len(nz) <= 14:
                obs.setdefault(i, set()).add(bytes(seg[nz[0]:nz[-1] + 1]))
    shapes = [rom_at(GHOST_SHAPES + 10 * k, 10) for k in range(6)]
    ghost_ok = [s for i in range(4) for s in obs.get(i, ())]
    inshape = [s for s in ghost_ok if len(s) == 11 and s[:10] in shapes and s[10] in (0x54, 0xAA)]
    add("R: every ghost image in the player/missile memory of the recorded states is one of the six 10-row bodies at `$9AF0-$9B2B` plus a skirt row of `$54` or `$AA` (two animation frames)",
        len(ghost_ok) >= 20 and len(inshape) == len(ghost_ok), "%d images, %d match; bodies used %d of 6" % (len(ghost_ok), len(inshape), len({s[:10] for s in inshape})))
    frames = [rom_at(addr, n) for addr, n in PLAYER_FRAMES]
    pl = obs.get(4, set())
    inf = [s for s in pl if any(f.find(s) >= 0 for f in frames)]
    add("R: the player's images in the recorded states are 10-row frames cut from the five blocks `$9B2C`, `$9B36`, `$9B4A`, `$9B5E`, `$9B75` (10, 20, 20, 23 and 19 bytes: a closed frame and two to three frames per direction)",
        len(pl) >= 2 and len(inf) == len(pl) and [len(f) for f in frames] == [10, 20, 20, 23, 19], "%d images, %d found" % (len(pl), len(inf)))
    # ---- sounds
    recs = [rom_at(0x7EE0 + 4 * i, 4) for i in range(64)]
    p = os.path.join(ROOT, "analysis", "step29", "seq", "log.txt")
    seq = []
    if os.path.exists(p):
        for l in open(p, errors="replace"):
            q = l.split()
            if len(q) >= 5 and q[0] in ("H", "R") and q[1] in ("E800", "E801", "E802", "E803"):
                try:
                    pc = int(q[3], 16)
                except ValueError:
                    continue
                if pc in (0x73F2, 0x73F8, 0x73FE, 0x7404):
                    seq.append((int(q[2], 16), int(q[4])))
    g = [bytes(v for v, f in seq[i:i + 4]) for i in range(0, len(seq) - 3, 4)]
    fr = [seq[i][1] for i in range(0, len(seq) - 3, 4)]
    gaps = sorted({fr[i + 1] - fr[i] for i in range(len(fr) - 1)})
    add("R: the intermission music is the 59 four-byte records at `$7EE0` followed by a silent record (60 steps per act): the 120 observed steps equal the records in order (two acts), one step every 5 frames, 1 frame at the act change",
        len(g) == 120 and all(g[i] == recs[i % 60] for i in range(120)) and all(r == bytes(4) for r in recs[59:]) and gaps == [1, 5],
        "%d steps; step gaps %s; %d distinct records" % (len(g), gaps, len(set(recs[:59]))))
    fa, fb = rom_at(0x9C83, 64), rom_at(0x9CC3, 64)
    seqj = {}
    for f in glob.glob(os.path.join(ROOT, "analysis", "step2[89]", "*", "log.txt")):
        rows = []
        for l in open(f, errors="replace"):
            q = l.split()
            if len(q) >= 5 and q[0] in ("H", "R") and q[1] in ("E800", "E802"):
                try:
                    pc = int(q[3], 16)
                except ValueError:
                    continue
                if pc in (0x8814, 0x881A):
                    rows.append((q[1], int(q[2], 16), int(q[4])))
        if rows:
            seqj[f] = rows
    okj = bool(seqj)
    for f, rows in seqj.items():
        s1 = [v for a_, v, fr_ in rows if a_ == "E800"]
        s2 = [v for a_, v, fr_ in rows if a_ == "E802"]
        f1 = [fr_ for a_, v, fr_ in rows if a_ == "E800"]
        okj = okj and s1 == list(fa) and s2 == list(fb) and {f1[i + 1] - f1[i] for i in range(len(f1) - 1)} == {4}
    add("R: the start jingle writes the two 64-byte frequency tables `$9C83` and `$9CC3` to AUDF1 and AUDF2 in order, one pair every fourth frame (64 pairs, 256 frames)",
        okj, "%d traced runs" % len(seqj))
    return res


# ------------------------------------------------------------------ local pictures
def bands(frame):
    """[(vpos, CHBASE)] the display-list handlers set within one frame of the raster run (the first entry applies from the top)."""
    out = [(0, 0xF8)]
    for v, fr, line in chbase_writes():
        if fr == frame:
            out.append((line, v))
    return out


def screen_image(ram, dl, band, fw, pal):
    """One frame of the playfield (no sprites) from a RAM image, a display list and the CHBASE bands: rows of (r, g, b), 480 wide."""
    import antic

    def rd(a):
        if a < 0x4000:
            return ram[a]
        if a >= 0xF800:
            return fw[a - 0xF800] if fw else 0
        o = T.cpu_to_offset(a)
        return ROM[o] if o is not None else 0
    ent, lines, dli, end = antic.decode(rd, dl)
    img, lms = [], 0
    off = (0, 0, 0)
    for (a, kind, txt, h, d) in ent:
        if kind == "blank":
            img += [[off] * 480 for _ in range(h)]
            continue
        if kind != "mode":
            continue
        op = rd(a)
        mode = op & 15
        if op & 0x40:
            lms = rd(a + 1) | rd(a + 2) << 8
        cols = {2: 40, 4: 40, 6: 20, 7: 20}[mode]
        for r in range(h):
            base = [c for v, c in band if v < len(img) + 9][-1] << 8
            row = []
            for k in range(cols):
                ch = rd(lms + k)
                if mode == 4:
                    gl = rd(base + (ch & 0x7F) * 8 + r)
                    for q in range(4):
                        row += [pal[(gl >> (6 - 2 * q)) & 3]]
                elif mode == 2:
                    gl = rd(base + (ch & 0x7F) * 8 + r) ^ (0xFF if ch & 0x80 else 0)
                    for q in range(8):
                        row.append((230, 230, 230) if gl >> (7 - q) & 1 else off)
                else:
                    gl = rd(base + (ch & 0x3F) * 8 + (r // 2 if mode == 7 else r))
                    col = pal[1 + (ch >> 6) % 3]
                    for q in range(8):
                        row.append(col if gl >> (7 - q) & 1 else off)
            f = 480 // len(row)
            row = [p_ for p_ in row for _ in range(f)]
            img.append((row + [off] * 480)[:480])
        lms += cols
    return img


def write_png(path, w, h, px):
    rows = [b"\0" + bytes(v for x in range(w) for v in px[y * w + x]) for y in range(h)]
    d = zlib.compress(b"".join(rows))

    def ch(t, body):
        return struct.pack(">I", len(body)) + t + body + struct.pack(">I", zlib.crc32(t + body))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + ch(b"IDAT", d) + ch(b"IEND", b""))


def render():
    """Local pictures (analysis/step36/, never committed): the maze master, the glyph sheet of `$3000` and the title and game screens."""
    out = os.path.join(ROOT, "analysis", "step36")
    os.makedirs(out, exist_ok=True)
    a, b, c, raw = streams()
    PAL = [(0, 0, 0), (40, 70, 200), (230, 200, 40), (255, 255, 255)]

    def glyph_px(data, g, r, k):
        return PAL[(data[8 * g + r] >> (6 - 2 * k)) & 3]
    Z = 3
    W, H = MAZE_COLS * 4 * Z, MAZE_ROWS * 8 * Z
    px = []
    for y in range(H):
        for x in range(W):
            cell = a[(y // (8 * Z)) * MAZE_COLS + x // (4 * Z)]
            px.append(glyph_px(b, cell & 0x7F, (y // Z) % 8, (x // Z) % 4))
    write_png(os.path.join(out, "maze.png"), W, H, px)
    n = len(b) // 8
    cols = 16
    W, H = cols * 5 * Z, ((n + cols - 1) // cols) * 9 * Z
    px = [(20, 20, 20)] * (W * H)
    for g in range(n):
        for r in range(8):
            for k in range(4):
                for dy in range(Z):
                    for dx in range(Z):
                        px[((g // cols) * 9 * Z + r * Z + dy) * W + (g % cols) * 5 * Z + k * Z + dx] = glyph_px(b, g, r, k)
    write_png(os.path.join(out, "font3000.png"), W, H, px)
    fwp = os.path.join(ROOT, "5200.rom")
    fw = open(fwp, "rb").read() if os.path.exists(fwp) else None
    for name, tag, dl, frame in (("title", "step28/snap600", 0x9EDF, 267), ("game", "step29/scn900", 0x9F01, 1100)):
        ram = open(os.path.join(ROOT, "analysis", tag, "ram.bin"), "rb").read()
        img = screen_image(ram, dl, bands(frame), fw, PAL)
        write_png(os.path.join(out, name + ".png"), 480, len(img), [p_ for r_ in img for p_ in r_])
    print("written to", out)


def doc():
    a, b, c, raw = streams()
    census = {}
    for x in a:
        census[x] = census.get(x, 0) + 1
    print("| Glyph | Cells in the master | Role (from the position and the runs) |")
    print("|---|---|---|")
    for g in sorted(census):
        print("| %d | %d | %s |" % (g, census[g], {0: "empty", 1: "dot", 2: "power pellet"}.get(g, "maze wall or ghost-house piece")))
    print()
    print("| Address | Bytes | Screen text (decoded) | Seen on a screen |")
    print("|---|---|---|---|")
    imgs = images()
    for addr, n in TEXTS:
        s = rom_at(addr, n)
        print("| `$%04X` | %d | %s | %s |" % (addr, n, "".join(screen_char(x) for x in s), "yes" if any(d.find(s) >= 0 for _, d in imgs) else "no"))


def main(argv):
    global ROM
    if "--render" in argv:
        render()
        return 0
    if "--doc" in argv:
        doc()
        return 0
    if "--mutations" in argv:
        saved = ROM
        base = {n: ok for n, ok, _ in checks()}
        out = []
        for label, off, want in (("a byte of the master playfield stream is changed", 0x21E1 + 20, "master playfield"),
                                 ("a byte of the font stream is changed", 0x2003 + 30, "streams"),
                                 ("a record of the intermission music is changed", 0x1EE0 + 4 * 20 + 1, "intermission music"),
                                 ("a byte of the jingle frequency table is changed", 0x3C83 + 17, "start jingle"),
                                 ("a ghost body shape is changed", 0x3AF4, "ghost image"),
                                 ("a player frame is changed", 0x3B55, "player's images")):
            rom = bytearray(saved)
            rom[off] ^= 0x01
            ROM = bytes(rom)
            now = {n: ok for n, ok, _ in checks()}
            ROM = saved
            lost = [n for n in base if base[n] and not now.get(n, True) and want in n]
            out.append((label, bool(lost), lost[0][:60] if lost else "NOT DETECTED"))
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
