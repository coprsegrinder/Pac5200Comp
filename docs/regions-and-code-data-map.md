# ROM loading, binary structure and the initial code/data map (Stages 21, 22 and 23)

Tool: `python -I tools/build_regions.py` writes the region database to the local, git-ignored folder `analysis/db/` (`rom_regions.json` and `.csv`); `--check` verifies it against the ROM. The database is **derived material** (ADR-0001): it is rebuilt from the ROM by the tool and never committed.
Status labels follow `docs/conventions.md`. The map describes what is established so far; "unclassified" means *not yet understood*, not *unused*.

## 1. Binary loading (Stage 21)
"Loading" the ROM means placing it in the memory model established in Step 9 (`docs/rom-layout.md`): two 8 KB chips, each mirrored (`$4000-$5FFF` and `$6000-$7FFF` = file `0x0000-0x1FFF`; `$8000-$9FFF` and `$A000-$BFFF` = file `0x2000-0x3FFF`), RAM `$0000-$3FFF`, hardware at `$C000/$D400/$E800`, firmware `$F800-$FFFF`. The model is stored in the database and used by every tool (`cpu_to_offset` in `tools/trace_opcodes.py`).
The ROM is loaded in three independent places, all consistent: the emulator (Altirra shows the same bytes at the mirrored addresses, T-018), the disassembler `da65` (used per chip in Steps 10-14) and the project's own tools. Nothing is imported into Ghidra (ADR-0003). (F-077)

## 2. Binary structure (Stage 22)
The 16,384-byte image consists of 39 regions (database, F-077). Totals:
| Class | Bytes | Share | Regions | Meaning |
|---|---|---|---|---|
| code | 6,927 | 42.3% | 12 | reached by tracing; the 12 regions are exactly the 12 trace spans (F-078) |
| unused_ff | 4,096 | 25.0% | 1 | `0x0000-0x0FFF`, never programmed |
| data_unclassified | 2,853 | 17.4% | 13 | not understood yet (section 4) |
| charset | 1,024 | 6.2% | 1 | `0x1C00-0x1FFF`, ROM font (CHBASE `$7C`) |
| fill_zero | 969 | 5.9% | 4 | zero fill: `0x11A3-0x11FF`, `0x16EA-0x1700`, `0x193A-0x1BFF`, `0x3F59-0x3FE7` |
| text | 352 | 2.1% | 2 | message block (screen codes and parameter bytes) |
| display_list | 104 | 0.6% | 4 | `0x154E` (RAM-list template, 29), `0x265F` (6), `0x3EDF` (34), `0x3F01` (35) |
| fill_ff | 35 | 0.2% | 1 | `0x17A7-0x17C9` |
| header | 24 | 0.1% | 1 | `0x3FE8-0x3FFF` |
Layout in file order: chip A starts with 4 KB unused, then code (`0x1000-0x11A2`, `0x1200-0x154D`), the RAM-list template and data (`0x154E-0x193x`), zero fill, the ROM font (`0x1C00-0x1FFF`); chip B starts with 902 bytes of unclassified data, then the program (`0x2386-0x3AD3`, with the 6-byte blank display list inside it), a 736-byte unclassified data block, the message block (with the two game display lists inside it), zero fill and the header.

## 3. Initial code regions (Stage 23)
- **Code = the 12 reached spans** (`$5000-$51A2`, `$5200-$554D`, `$8386-$865E`, `$8665-$8BE0`, `$8BEC-$928F`, `$92C2-$9415`, `$94B0-$97AC`, `$97B4-$9851`, `$985B-$98B0`, `$98CD-$9953`, `$9972-$99FC`, `$9A06-$9AD3`). Entry points and handlers are in `docs/entry-points-and-dependencies.md`.
- **No convincing unreached code was found (F-079).** Two independent searches of the unclassified bytes:
  1. *Straight-line decode scan:* from every unclassified offset, decode documented 6502 instructions until a return, a join with reached code, an illegal opcode or `BRK`. Only 54 offsets (in 9 short clusters, the longest 13 instructions) pass even a lax test (at least 6 instructions); nearly all lie in the ROM font (`0x1C40-0x1CFF`), the rest in a short stretch near `0x2031`. These are almost certainly coincidences in data and are recorded as "weak candidates", not code.
  2. *Pointer-word scan:* of 489 words in unclassified bytes that happen to point at an instruction start of reached code, only 25 small groups exist, nearly all inside the font data (accidental). No genuine jump or dispatch table was found. This agrees with the absence of indirect jumps in the reached code (F-054/F-059).
  Conclusion (Hypothesis, supported): essentially all executable code has been reached; the remaining ~2.9 KB are data. This will be confirmed or corrected by the full disassembly and by execution traces (Stage 53).
- **Correction (F-080):** the 19-byte run of `$04` at `0x3F0A-0x3F1C`, which `docs/toolchain-clues.md` called a "data table", is part of the title-screen display list at `$9F01` (23 mode-4 line entries).

> **Update (Step 16):** the database now has 46 regions: compressed streams, a dictionary and a sound table were identified, and unclassified data fell from 2,853 to 1,891 bytes. The tables below show the Step 15 state; the current state is in `docs/data-classification.md` section 4.

## 4. Unclassified data regions (the work list for Stages 24-29 and 49)
| File range | CPU | Bytes | Referenced read addresses inside | Remark |
|---|---|---|---|---|
| `0x2000-0x2385` | `$8000-$8385` | 902 | 0 | before the entry point; not referenced by reached code; unknown purpose |
| `0x156B-0x16E9` | `$556B-$56E9` | 383 | 7 | follows the RAM-list template; parameter/pattern data |
| `0x1701-0x17A6` | `$5701-$57A6` | 166 | 0 | |
| `0x17CA-0x1939` | `$57CA-$5939` | 368 | 4 | |
| `0x3AD4-0x3DB3` | `$9AD4-$9DB3` | 736 | 31 | the largest referenced table area (just before the message block); includes font-like data copied to RAM |
| `0x3416-0x34AF` | `$9416-$94AF` | 154 | 1 | between code spans |
| `0x3290-0x32C1`, `0x38B1-0x38CC`, `0x3954-0x3971`, `0x2BE1-0x2BEB`, `0x37AD-0x37B3`, `0x3852-0x385A`, `0x39FD-0x3A05` | | 11 to 50 each | 1 to 7 | small tables embedded in the code |
They are classified by how reached code reads them (index tables, graphics, sound, level data) in later stages.

## 5. Verification of the database
`--check` re-derives the database from the ROM and verifies: complete coverage with no gaps or overlaps, fill regions contain only their fill byte, class totals add up to 16,384, the database belongs to this ROM and is not stale. Negative tests (a mislabelled region, a missing region, a modified ROM) are detected (T-045 to T-047).

## 6. Open questions
1. Purpose of the 902-byte block before the entry point, and of the 710-byte zero block `$593A-$5BFF` (reserved space? RAM image?).
2. Exact boundaries of embedded tables inside code (needed for the bit-exact rebuild, Stage 27+).
3. Final confirmation that no further code exists (dynamic traces).
