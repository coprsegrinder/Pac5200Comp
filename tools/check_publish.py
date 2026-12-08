"""Check what a push would send (Phase XIII, ADR-0001): every file of every commit.

Looks for runs of bytes of Pac-Man.a52 or 5200.rom, as they are or written out as numbers in text ($A9, 0xA9, A9, 169), and for
file names that ADR-0001 keeps local. A run is WINDOW bytes with at least DISTINCT different values, so that fills and ramps do
not count. Not looked for: bytes in another encoding (base64, compressed) and pictures of the game.

Usage: python -I tools/check_publish.py        exit code 0 = pass; needs both ROM files in the main folder
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WINDOW = 12
DISTINCT = 6
ROMS = ("Pac-Man.a52", "5200.rom")
LOCAL_ONLY = re.compile(r"\.(a52|bin|rom|car|atr|xex|exe|dll|zip|bmp|wav)$|^(original|analysis|assets|extracted|traces|save|archive)/"
                        r"|^src/reconstruction/|^release/(?!\.gitkeep$)|^Screenshots/", re.IGNORECASE)
HEX = re.compile(r"(?:(?:0x|\$)[0-9A-Fa-f]{2}\b|\b[0-9A-Fa-f]{2}\b)(?:[ \t\r\n,|]+(?:(?:0x|\$)[0-9A-Fa-f]{2}\b|[0-9A-Fa-f]{2}\b))+")
DECIMAL = re.compile(r"\b\d{1,3}\b(?:[ \t\r\n]*,[ \t\r\n]*\d{1,3}\b)+")


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, check=True).stdout


def windows(data):
    for i in range(len(data) - WINDOW + 1):
        part = data[i:i + WINDOW]
        if len(set(part)) >= DISTINCT:
            yield part


def rom_windows():
    table = {}
    for name in ROMS:
        path = os.path.join(ROOT, name)
        if not os.path.exists(path):
            sys.exit("FAIL: %s is needed in the main folder" % name)
        with open(path, "rb") as f:
            data = f.read()
        for i in range(len(data) - WINDOW + 1):
            part = data[i:i + WINDOW]
            if len(set(part)) >= DISTINCT:
                table.setdefault(part, "%s+$%04X" % (name, i))
    return table


def written_numbers(data):
    text = data.decode("latin-1")
    for pattern, digits, base in ((HEX, r"([0-9A-Fa-f]{2})\b", 16), (DECIMAL, r"\d+", 10)):
        for run in pattern.findall(text):
            values = [int(v, base) for v in re.findall(digits, run)]
            if len(values) >= WINDOW and max(values) < 256:
                yield bytes(values)


def history_blobs():
    """Every (blob, path) of every commit that any reference reaches."""
    found = {}
    for commit in git("rev-list", "--all").decode().split():
        for entry in git("ls-tree", "-r", "-z", "--full-tree", commit).split(b"\0"):
            if entry:
                meta, path = entry.split(b"\t", 1)
                found.setdefault((meta.split()[2].decode(), path.decode("utf-8")), commit)
    return found


def contents(blobs):
    result = subprocess.run(["git", "cat-file", "--batch"], cwd=ROOT, input="".join(b + "\n" for b in blobs).encode(),
                            capture_output=True, check=True).stdout
    at = 0
    for blob in blobs:
        end = result.index(b"\n", at)
        size = int(result[at:end].split()[2])
        yield blob, result[end + 1:end + 1 + size]
        at = end + 2 + size


def main():
    table = rom_windows()
    found = history_blobs()
    paths = {}
    for blob, path in found:
        paths.setdefault(blob, set()).add(path)
    names = sorted({p for _, p in found if LOCAL_ONLY.search(p)})
    matches = []
    for blob, data in contents(sorted(paths)):
        for source in [data, *written_numbers(data)]:
            hit = next((part for part in windows(source) if part in table), None)
            if hit:
                matches.append("%s (blob %s) holds %s" % (", ".join(sorted(paths[blob])), blob[:8], table[hit]))
                break
    print("%d commits, %d different files in them" % (len(git("rev-list", "--all").split()), len(paths)))
    for name in names:
        print("  LOCAL ONLY " + name)
    for match in sorted(matches):
        print("  ROM BYTES " + match)
    failed = bool(matches) or bool(names)
    print("RESULT: " + ("FAIL" if failed else "PASS"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
