#!/usr/bin/env python3
"""Stage 78: record what the original game's hardware reads were, in Altirra, to check the port's hardware subsystems.

Two runs (Altirra with the 5200 firmware and the cartridge, ADR-0003; all output stays local, ADR-0001):

  idle    START at frame 700, nobody touches the pots: the ghosts come for Pac-Man (touches, the death), M2PF bits 0 (walls) and 2 (dots) seen;
  random  the POKEY RANDOM register read at every vertical blank, and by the game itself at `$9A47`;
  audio   every write to POKEY and POKEY's status (`.pokey`) at every vertical blank (Step 50: checks the audio model).

For every vertical blank (`$85D1`, the start of a main pass) the debugger dumps the player/missile memory `$2300-$27FF`
and the screen `$0C00-$0FFF`, and logs every write to HPOSP0-HPOSM3 (`$C000-$C007`) and HITCLR (`$C01E`) and every read of
the collision registers M1PL, M2PL and M2PF (`$C009`, `$C00A`, `$C002`) at `$88A1` with the scan line and cycle. `parse`
turns the log into `analysis/step49/captures.txt` for `tests/test_hw.cpp`.

Usage: python -I tools/capture_hw.py [run idle|random|audio] [parse]
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import altirra_run as A  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "analysis", "step49")


def commands(kind, last):
    W = A.WORK
    c = [".logopen " + os.path.join(W, "log.txt"),
         'bx "pc=$85D1 and @frame>=700 and @t0=$00" "r @t0 $01; r a 0c; r pc 85e5; g"']
    if kind == "idle":
        c += ['bta -q w C000 L8 "W %04X %02X f=%d v=%d h=%d" address value @frame @vpos @hpos',
              'bta -q w C01E L1 "H f=%d v=%d h=%d" @frame @vpos @hpos',
              'bt -q PC "C f=%d v=%d h=%d M1PL=%02X M2PL=%02X M2PF=%02X" @frame @vpos @hpos db($C009) db($C00A) db($C002)'.replace("PC", "88A1"),
              'bx -n "pc=$85D1 and @frame>=940" "db 3000 L400; g"',
              'bx "pc=$85D1 and @frame>=941" "? @frame; db 2300 L500; db 0C00 L400; g"']
    if kind == "audio":
        # every write to POKEY (`$E800-$E80F`) with its cycle, and POKEY's own status (`.pokey`: for every channel the output
        # flip-flop and the cycles until its divider fires) at every vertical blank of the start jingle and the first play
        c += ['bta -q w E800 L10 "P %04X %02X f=%d v=%d h=%d" address value @frame @vpos @hpos',
              'bx "pc=$85D1 and @frame>=700" "? @frame; ? @vpos; ? @hpos; .pokey; g"']
    if kind == "random":
        c += ['bt -q 85D1 "R f=%d v=%d h=%d rnd=%02X" @frame @vpos @hpos db($E80A)',
              'bt -q 9A4A "G f=%d v=%d h=%d a=%02X" @frame @vpos @hpos @a',
              'bt -q 9A06 "T f=%d v=%d h=%d" @frame @vpos @hpos']
    c += ['bx "pc=$85D3 and @frame>=%d" ".logclose; .writemem %s 0 L1"' % (last, os.path.join(W, "done.flag")), "g"]
    return c


def run(kind):
    last = {"idle": 2600, "random": 3200, "audio": 1300}[kind]
    ok = A.run(commands(kind, last), A.WORK, timeout=1500)
    os.makedirs(OUT, exist_ok=True)
    data = open(os.path.join(A.WORK, "log.txt"), errors="replace").read()
    open(os.path.join(OUT, kind + ".log"), "w", newline="\n").write(data)
    print(kind, "ok" if ok else "TIMEOUT", len(data), "bytes")


def parse_dump(lines, i, count):
    """The bytes of a debugger `db` dump that starts at lines[i]: returns (bytes, next index)."""
    out = bytearray()
    while len(out) < count:
        m = re.match(r"^([0-9A-F]{4}):((?: [0-9A-F]{2}){1,16})", lines[i])
        if not m:
            raise ValueError("dump line expected: " + lines[i])
        out += bytes(int(x, 16) for x in m.group(2).split())
        i += 1
    return bytes(out), i


def parse(kind):
    """Pairs every vertical blank's snapshot with the collision read of the pass that follows it. The pairing is by order, not by
    frame number (a slow pass reads after the next frame has begun); a record counts when the previous pass wrote HITCLR after
    its own read, so that the read is of one display."""
    lines = open(os.path.join(OUT, kind + ".log"), errors="replace").read().split(chr(10))
    hpos = {a: 0 for a in range(0xC000, 0xC008)}
    font = None
    records = []
    h_seen = False
    i = 0
    cur = None
    while i < len(lines):
        ln = lines[i]
        m = re.match(r"^W ([0-9A-F]{4}) ([0-9A-F]{2}) f=(\d+)", ln)
        if m:
            hpos[int(m.group(1), 16)] = int(m.group(2), 16)
        elif re.match(r"^H f=(\d+)", ln):
            h_seen = True
        elif ln.startswith("@frame = "):
            frame = int(ln.split()[2])
            i += 1
            try:
                pm, i = parse_dump(lines, i, 0x500)
                scr, i = parse_dump(lines, i, 0x400)
            except (ValueError, IndexError):
                break                               # the log ends in the middle of a dump
            cur = {"frame": frame, "hpos": [hpos[a] for a in range(0xC000, 0xC008)], "pm": pm, "screen": scr, "reads": None,
                   "clear_before": h_seen}
            records.append(cur)
            continue
        elif ln.startswith("3000:") and font is None:
            font, i = parse_dump(lines, i, 0x400)
            continue
        else:
            m = re.match(r"^C f=(\d+) v=(\d+) h=(\d+) M1PL=([0-9A-F]{2}) M2PL=([0-9A-F]{2}) M2PF=([0-9A-F]{2})", ln)
            if m:
                if cur is not None and cur["reads"] is None:
                    cur["reads"] = tuple(int(m.group(k), 16) for k in (4, 5, 6))
                h_seen = False
        i += 1
    out = []
    for r in records:
        if r["reads"] is not None and r["clear_before"]:
            out.append("F;%d;%s;%02X,%02X,%02X;%s;%s" % (r["frame"], "".join("%02X" % b for b in r["hpos"]), *r["reads"], r["pm"].hex(), r["screen"].hex()))
    return font, out


def parse_random():
    """RANDOM samples (the absolute cycle, the value) and the scan lines at which the pass enters the ghost-target routine."""
    text = open(os.path.join(OUT, "random.log"), errors="replace").read()
    samples, seen = [], set()
    for m in re.finditer(r"^R f=(\d+) v=(\d+) h=(\d+) rnd=([0-9A-F]{2})", text, re.M):
        f, v, h = int(m.group(1)), int(m.group(2)), int(m.group(3))
        if f not in seen:
            seen.add(f)
            samples.append(((f * 262 + v) * 114 + h, int(m.group(4), 16)))
    entries = [(int(m.group(2)), int(m.group(3))) for m in re.finditer(r"^T f=(\d+) v=(\d+) h=(\d+)", text, re.M)]
    reads = [(int(m.group(2)), int(m.group(3))) for m in re.finditer(r"^G f=(\d+) v=(\d+) h=(\d+)", text, re.M)]
    return samples, entries, reads


def parse_audio():
    """The POKEY writes (absolute cycle, register, value) and the status Altirra printed at each vertical blank: for every channel
    the cycles until its divider fires."""
    text = open(os.path.join(OUT, "audio.log"), errors="replace").read()
    writes = [((int(f) * 262 + int(v)) * 114 + int(h), int(a, 16) - 0xE800, int(val, 16))
              for a, val, f, v, h in re.findall(r"^P (E8..) (..) f=(\d+) v=(\d+) h=(\d+)", text, re.M)]
    snaps = []
    pat = r"@frame = (\d+).*?\n@vpos = (\d+).*?\n@hpos = (\d+).*?\n((?:AUDF\d: .*\n){4})"
    for m in re.finditer(pat, text):
        cycle = (int(m.group(1)) * 262 + int(m.group(2))) * 114 + int(m.group(3))
        until = [int(x) for x in re.findall(r"\((\d+) cycles until fire\)", m.group(4))]
        snaps.append((cycle, until))
    return writes, snaps


def main(argv):
    if "run" in argv:
        run(argv[argv.index("run") + 1])
    if "parse" in argv:
        fonts, lines = None, []
        for kind in ("idle",):
            if os.path.exists(os.path.join(OUT, kind + ".log")):
                f, o = parse(kind)
                fonts = fonts or f
                lines += ["# " + kind] + o
                print(kind, len(o), "records")
        if os.path.exists(os.path.join(OUT, "random.log")):
            samples, entries, reads = parse_random()
            lines += ["# random"] + ["R;%d;%d" % smp for smp in samples]
            cycles = sorted(v * 114 + h for v, h in entries)
            print("random", len(samples), "samples;", len(entries), "pass entries of the ghost-target routine, median cycle of the frame",
                  cycles[len(cycles) // 2] if cycles else None, ";", len(reads), "reads by the game itself")
        if os.path.exists(os.path.join(OUT, "audio.log")):
            aw, asn = parse_audio()
            lines += ["# audio"] + ["W;%d;%d;%d" % w for w in aw] + ["S;%d;%s" % (c, ",".join(str(u) for u in us)) for c, us in asn]
            print("audio", len(aw), "POKEY writes,", len(asn), "status snapshots")
        with open(os.path.join(OUT, "captures.txt"), "w", newline="\n") as f:
            f.write("FONT;%s\n" % fonts.hex())
            f.write("\n".join(lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
