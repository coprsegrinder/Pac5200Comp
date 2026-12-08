"""Check the documentation against the repository (Stages 91-98).

Four checks: the files named in backticks in the documents exist; docs/README.md names every document; docs/source-guide.md
names every source file of the port, the tests and the tools; docs/symbols.md equals what tools/gen_disasm.py writes (skipped
without the ROM and its analysis database). The logs and step reports are history and are not checked for file names.

Usage: python -I tools/check_docs.py        exit code 0 = pass
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HISTORY = ("docs/findings-log.md", "docs/test-log.md", "docs/progress.md", "docs/step-reports/")
EXTENSIONS = r"\.(?:cpp|hpp|py|md|cmake|slang|slangp|inc)$"
# named in the documents but not files of the repository
NOT_FILES = {"GenConsoleFont.cmake", "cmake/GenConsoleFont.cmake", "console_font.cpp", "pm/hw/console_font.hpp",  # until Step 82
             "RESTORE.md",  # written into each archive
             "ADR-NNNN-short-title.md", "step-NNN.md", "docs/step-reports/step-NNN.md"}


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return f.read()


def repository_files():
    out = subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], cwd=ROOT, capture_output=True, text=True, check=True)
    return [p for p in out.stdout.split("\n") if p and os.path.exists(os.path.join(ROOT, p))]


def missing_files(files):
    names = {os.path.basename(p) for p in files}
    found = []
    for doc in files:
        if not doc.endswith(".md") or doc.startswith(HISTORY) or doc.startswith("third-party/"):
            continue
        for quoted in re.findall(r"`([^`\n]+)`", read(doc)):
            for word in quoted.split():
                word = word.strip(",;:()")
                if word in NOT_FILES or re.search(r"[{}*<>]", word) or not re.search(EXTENSIONS, word):
                    continue
                if os.path.basename(word) not in names:
                    found.append("%s names %s" % (doc, word))
    return found


def not_indexed(files):
    index = read("docs/README.md")
    return ["docs/README.md does not name %s" % os.path.basename(p) for p in files
            if re.match(r"docs/[^/]+\.md$", p) and p != "docs/README.md" and "`%s`" % os.path.basename(p) not in index]


def not_in_guide(files):
    guide = read("docs/source-guide.md")
    words = set()
    for quoted in re.findall(r"`([^`\n]+)`", guide):
        for word in re.split(r"[\s/]+", quoted):
            words.add(os.path.splitext(word)[0])
    left = []
    for p in files:
        if not re.match(r"(src/port/(app|hw|core)/.*\.(hpp|cpp)|tests/.*\.(cpp|hpp|cmake)|tools/[^/]+\.py)$", p):
            continue
        stem = os.path.splitext(os.path.basename(p))[0]
        if p.startswith("src/port/core/"):
            # the core is described by module
            parts = p.split("/")
            stem = parts[-2] if parts[-2] not in ("pm", "src") else stem
        if stem in ("png_vectors", "pinned_pictures"):  # generated test data
            continue
        if stem not in words:
            left.append("docs/source-guide.md does not name %s" % p)
    return left


def symbols_differ():
    if not os.path.exists(os.path.join(ROOT, "Pac-Man.a52")) or not os.path.isdir(os.path.join(ROOT, "analysis", "db")):
        print("  (symbols.md not compared: no ROM or analysis database)")
        return []
    with tempfile.TemporaryDirectory() as tmp:
        table = os.path.join(tmp, "symbols.md")
        subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "gen_disasm.py"), "--out", tmp, "--symbols", table],
                       cwd=ROOT, capture_output=True, check=True)
        with open(table, encoding="utf-8") as f:
            return [] if f.read() == read("docs/symbols.md") else ["docs/symbols.md differs from what gen_disasm.py writes"]


def main():
    files = repository_files()
    failed = 0
    for title, problems in (("files named in the documents exist", missing_files(files)),
                            ("the index names every document", not_indexed(files)),
                            ("the source guide names every source file", not_in_guide(files)),
                            ("symbols.md equals the generator's output", symbols_differ())):
        print("%s %s" % ("FAIL" if problems else "PASS", title))
        for p in problems:
            print("  " + p)
        failed += bool(problems)
    print("RESULT: " + ("FAIL" if failed else "PASS"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
