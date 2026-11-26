# Analysis environment assessment (Stage 10, part 1) - PROPOSAL, nothing installed

Date: 2026-11-26. Facts below come from web search results and are **not yet verified** against the actual
downloads (to be checked at install time: version, licence file, checksum, source URL). Status: awaiting user decision.

## 1. What the project needs

| Need | Why | Already on this machine? |
|---|---|---|
| Disassembler | Turn ROM bytes into instructions; trace-guided to separate code from data (Stages 26-30) | No |
| Assembler + linker | Rebuild the exact ROM from annotated source (the bit-exact gate) | No |
| Emulator with debugger | Run the original, set breakpoints, inspect memory/registers, record traces (Stages 51-60) | No |
| Scripting | Automate tracing, comparison, tests | Python 3.14: yes |
| C/C++ toolchain, CMake, Ninja | Native Windows port (Phase XI) | Yes (WinLibs GCC/Clang) |
| Git, GitHub CLI | Version control | Yes |

## 2. Candidates

### Assembler / linker / disassembler: cc65 suite (ca65, ld65, da65)
- Free, small, command-line, Windows builds exist; reportedly licensed zlib (verify in download). Lists the Atari 5200 among supported targets
  (https://cc65.github.io/doc/atari5200.html). Windows snapshot zips are built by the project's CI (mirror pages seen; official download URL to confirm).
- Fit: ca65/ld65 can build a ROM to an exact byte layout; da65 can produce a first-pass disassembly from an info file.
- Risk: snapshot builds are not versioned releases; pin the exact version/hash used and record it for reproducibility.

### Disassembly/analysis: own Python tooling (recommended) vs Ghidra
- **Own Python tools** (a small trace-guided 6502-family disassembler plus annotation database in `tools/`): the ROM is only 16 KB, we need
  deterministic output, and the same tools are what the final "build from your own ROM" feature (ADR-0001) requires.
  Cost: I write it; I validate it against da65 (two independent disassemblers must agree on every instruction).
- **Ghidra** (free, NSA open source, built-in 6502 support per its FAQ): strong decompiler/cross-reference UI.
  Needs a JDK: search results conflict (JDK 21 vs 25); this machine has Java 15, which is too old, so a newer JDK would be installed.
  Heavy, interactive, projects are binary databases (poor for reproducible text-based documentation). Optional later for visualisation only.

### Emulator + debugger (choice needs user input; see section 4)
| Option | Reported strengths | Reported concerns |
|---|---|---|
| **Altirra** (Windows, GPL v2; site lists 4.40) https://virtualdub.org/altirra | Emulates the 5200 per Emulation General Wiki; described as having a very well equipped debugger; says it contains an internal kernel so no Atari firmware ROMs are needed | A built-in replacement for the 5200 firmware may behave differently from the real one. Whether the game depends on firmware details is unknown. Scriptability for batch tracing is not confirmed |
| **MAME** (cross-platform, open source) | Debugger and Lua scripting suit automated tracing; has a 5200 driver (its hash list was used in Step 2) | Normally needs the original 5200 firmware ROM, which is not in the project and not freely distributable |
| **atari800** (open source, https://github.com/atari800/atari800) | Supports 5200 per its project page; has a monitor/debugger | Same firmware question; debugger less capable than the others |

## 3. Cross-cutting issue: platform firmware
Machines of this kind run the cartridge on top of a built-in firmware ROM (start-up code, interrupt handlers, input routines).
Whether this ROM calls into it is not yet known (Stages 15-18 will tell). If it does, exact reproduction (ADR-0002) means we eventually
need to reproduce the firmware behaviour too, and verification is strongest with the real firmware. That image is copyrighted and not in the project.
I will not download one without your explicit approval.

## 4. Proposed choices (for approval)
1. **Assembler/linker/disassembler:** cc65 (official project builds), pinned and checksummed.
2. **Analysis:** own Python tooling, cross-checked against da65; Ghidra not installed for now (revisit if needed).
3. **Emulator:** Altirra first, for interactive observation and debugging (no firmware download needed).
   MAME added later only if scripted tracing is needed, and only with your approval of any firmware source.
4. **Installation location:** `F:\Ports\Pac-Man - Atari 5200\tools\external\` is git-ignored (third-party binaries are not committed);
   `docs/tooling.md` will record exact versions, URLs and SHA-256 of every download so the setup is reproducible.
5. Every install is its own step, verified (version check, hash), reported and approved.

## 5. Questions for the user
- Q1. Do you approve choices 1-3 above?
- Q2. Do you already own a legally obtained copy of the console firmware (often called the BIOS), or are you comfortable with
  starting without one? Without it, early work proceeds using Altirra's built-in replacement and results involving firmware are marked unverified.
