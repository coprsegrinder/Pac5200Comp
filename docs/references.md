# Supporting material survey (Stage 5) and duplicate/dependency record (Stage 8)

Survey date: 2026-11-26. **Nothing was downloaded** (except MAME's public hash list in Step 2). Entries are
pointers found by web search. Their contents and accuracy are NOT yet verified. Reliability: A = manufacturer,
B = established emulator/tool project documentation, C = fan/forum (treat as leads only).

## 1. Platform documentation (for Stages 13-20)

| Source | Rel. | What it appears to cover | Note |
|---|---|---|---|
| CX-5200 Field Service Manual, Rev 3 (June 1983): https://www.atarimania.com/documents/Atari_5200_Field_Service_Manual.pdf (also on archive.org) | A | Official hardware description incl. ANTIC, GTIA, POKEY pin-outs and diagnostics | Repair-oriented, not a register-level programmer's reference |
| Altirra Hardware Reference Manual: https://www.Virtualdub.org/downloads/Altirra%20Hardware%20Reference%20Manual.pdf | B | Modern, detailed reference for the Atari 8-bit chips and the 5200 | Only the table of contents was seen in search |
| Atari Hardware Manual (Atari 8-bit): https://www.strotmann.de/~cas/Infothek/AtariReferenceManual/atarihardwarereference.pdf | A | Chip registers for the 8-bit line | 5200 uses the same chip family but some register addresses differ; must be checked |
| De Re Atari: https://www.atarimania.com/8bit/files/De-Re-Atari.pdf | A/C | Programming guide for the 8-bit line | Context only |
| cc65 Atari 5200 notes: https://cc65.github.io/doc/atari5200.html | B | Cartridge layout and memory use as seen by a development toolchain | Candidate source for header format |
| atari800 `cart.txt`: https://sources.debian.org/src/atari800/5.2.0-2/DOC/cart.txt | B | Cartridge image formats | Possible container-format reference |
| MAME `a5200.hsi` hash list: https://sources.debian.org/src/mame/0.228%2Bdfsg.1-1/hash/a5200.hsi | B | ROM identifications (used in Step 2) | CC0 |

**Gaps found:** No single authoritative 5200 programmer's memory map was located. The cartridge-header format at
the end of the image (F-004) could not be confirmed from search results: sources describe the Atari 400/800 header,
and it is not established that the 5200 uses the same one. These must be settled from primary documentation or
emulator source in Stages 13-20. The system firmware (BIOS) is a separate item not present here (see section 3).

## 2. Information about this specific game (leads only, class C unless noted)

- No published full disassembly or annotated source of 5200 Pac-Man was found. A 2006 forum post mentions a
  partial hobbyist disassembly. The search did not find it.
- Comparison pages (https://www.atariprotos.com/other/gamediff/pacman/pacman.htm, https://tcrf.net/Pac-Man_(Atari_5200),
  https://www.ataricompendium.com/game_library/easter_eggs/5200/52pacman.html) mention differences between revisions
  and some bugs, e.g. a fruit/"key" bug, ghosts not returning from flashing on the 5th key in the first revision.
  These claims are **unverified** and are useful later as test hints: the original must reproduce its own bugs (ADR-0002).
- Cartridge history on atariprotos lists a 10/5/82 demo and a 6/23/83 final EPROM version. Which one our ROM is
  remains unknown (F-012).

## 3. Platform evidence (hypothesis, not confirmed)

The platform was NOT assumed. Evidence so far: file extension `.a52`, the MAME 5200 hash list match (F-008), the
trailing 64-byte structure (F-004) and the folder name. This is a **hypothesis**, to be confirmed in Stages 13-16
by analysing the code itself. Required platform firmware (if any) is not present in the project; whether it is
needed for emulation will be determined in Stage 10/51 and the user asked before anything is downloaded.

## 4. Duplicates, dependencies, versions (Stage 8)

- **Duplicates:** none (inventory, `docs/file-inventory.md`). The ROM has no identical copy in the project folder.
- **Shared components / external files:** none present. The ROM is a single self-contained 16 KB file.
- **Other versions:** no other ROM revisions present; the existing one is not the "bad address line" variant (F-009).
- **Runtime dependencies of the ROM** (firmware, hardware): unknown, to be determined in Stages 15-18.
- **Conclusion:** Stage 8 is complete for the file level. Software-level dependencies are deferred to Stage 18.
