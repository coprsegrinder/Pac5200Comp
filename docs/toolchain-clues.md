# Toolchain and development-style clues (Stage 17)

Method: `python -I tools/toolchain_clues.py` reports facts from the ROM bytes and the reached-code set (3,369 instructions, see `docs/cpu-and-instruction-set.md`).
This document interprets them. **Conclusion up front: the ROM contains no signature of the original assembler, version, build date or tool, so the toolchain cannot be identified from the ROM.** What can be said is the programming *style*, which matters for the reconstruction.

## 1. Facts
**Text (F-050, F-051)**
- No ASCII text, tool signatures, dates, version stamps or copyright strings anywhere in the file. The only text is stored as ANTIC screen codes (not ASCII): the 20-byte title and 2-byte year in the cartridge header, and a block of on-screen messages in file `0x3DB4-0x3F59` (CPU `$9DB4-$9F59`): HIGH SCORE, CHANGE DIFFICULTY, PRESS START TO..., PLAYER GAME, PRESS 1-2 PLAYER, PRESS GAME LEVEL, PLAY GAME and others. Reached code reads many entries of this block (16 distinct addresses).
- **Author credit:** the text "BY JAMES ANDREASEN" is stored as screen codes at file `0x3E7E-0x3E93` ("BY" at `0x3E7E`, "JAMES" at `0x3E81`, "ANDREASEN" at `0x3E8B`; CPU `$9E7E...`). Reached code reads it (`LDA` at `$979D` and `$97A3`).
  Public sources (class C: https://tcrf.net/Pac-Man_(Atari_5200), https://www.ataricompendium.com/game_library/easter_eggs/5200/52pacman.html) describe it as a hidden credit shown after entering the keypad sequence `0722626` and name James Andreasen as the programmer and Alan Murphy as graphics artist (F-058, not verified here). This is a useful future manual test: enter the sequence at the title screen and check the text appears.

**Padding and gaps (F-052)**
| File range | CPU (canonical) | Fill | Note |
|---|---|---|---|
| `0x0000-0x0FFF` | `$4000-$4FFF` | `FF` | 4 KB never programmed (erased EPROM pattern) |
| `0x11A3-0x11FF` | `$51A3-$51FF` | `00` | zero fill that ends exactly at the page boundary `$5200` |
| `0x16EA-0x1700` | `$56EA-$5700` | `00` | 23 bytes inside the code/data area |
| `0x17A7-0x17C9` | `$57A7-$57C9` | `FF` | 35 bytes of FF inside the area (not a block boundary) |
| `0x193A-0x1C0E` | `$593A-$5C0E` | `00` | 725 bytes (possibly an uninitialised table or a reserved area) |
| `0x1FCC-0x1FFF` | `$5FCC-$5FFF` | `00` | zero fill to the end of the first chip |
| `0x3F0A-0x3F1C` | `$9F0A-$9F1C` | `04` | 19 identical bytes: part of the title display list at `$9F01` (mode-4 line entries); corrected in Step 15 (F-080), not a data table |
| `0x3F58-0x3FE7` | `$9F58-$9FE7` | `00` | 144 bytes before the header at `$9FE8` |

**Addressing habits (F-053):** in the reached code, 828 instructions use zero-page forms and **none** uses an absolute-mode instruction with a zero-page operand. So either the assembler chose the short form automatically or the programmer always did.

**Control-flow idioms (F-054, F-055):** 634 conditional branches; 15 are the inverted-branch-over-`JMP` long-branch idiom (e.g. a short branch skipping a 3-byte `JMP`); 9 have offsets of 100 bytes or more; 47 cross a page boundary (a 1-cycle penalty; not tuned away). Calls pass values in registers and zero page. There are no stack-frame idioms: no `TSX`, no `PHP/PLP`, a single `NOP`, `PHA/PLA` only in balanced pairs (10 each). 121 distinct `JSR/JMP` targets, only 7 on 16-byte boundaries (random expectation about 8): no routine alignment.
**Block origins (F-056, hypothesis):** jump/call targets on page boundaries exist at `$7000`, `$7200` (mirrors of `$5000`, `$5200`) and `$8700`, and zero fill ends at `$5200`. This suggests code blocks assembled from page-aligned origins, but it is not proof.

## 2. Interpretation
- **Hypothesis (supported):** the program was hand-written in 6502 assembly language, not compiled from a high-level language. The evidence is the absence of runtime-library and stack-frame patterns plus the long-branch idiom. A compiler could still have produced it; this is "no sign of one", not proof.
- **Not determinable:** assembler name/version, linker, development machine, build date. (Public history says Atari developed internally; no tool details found. Not pursued further.)
- Nothing in the reached code indicates compression, encryption, bank switching or self-modifying code: it contains no absolute writes into cartridge address space and no jump or call into RAM (so no code is copied to RAM and executed). Unreached code is not covered by this statement.

## 3. What this means for the reconstruction (proposals, not decisions)
1. A modern assembler (ca65) can reproduce the bytes: it picks zero-page forms automatically for known zero-page symbols, matching the original's habit (zero absolute-to-zero-page instances). Any deviation shows up in the bit-exact rebuild gate, so no special handling is assumed until then.
2. Fill regions must be reproduced explicitly (FF block, zero fills at specific lengths, the `04` run). Keep them as labelled data in the source.
3. Long-branch `JMP` idioms and page-crossing branches must be kept as they are (they affect timing).
4. Names will be inferred (`inferred` marking per `docs/conventions.md`); there are no original symbols.
5. The credit text and the hidden keypad sequence will be preserved and tested.

## 4. Open questions
- What the 725 zero bytes at `$593A-$5C0E` are (reserved RAM image? table of zero entries?). Settled by Stage 29.
- Whether any unreached code is relocated to RAM at run time.
