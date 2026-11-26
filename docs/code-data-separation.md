# Instruction boundary verification and code/data separation (Stages 28 and 29)

Tools: `python -I tools/verify_boundaries.py` (Stage 28), `python -I tools/table_extents.py` and the region database `python -I tools/build_regions.py` (Stage 29). Status labels as in `docs/conventions.md`. Addresses are program addresses (`$6000-$9FFF`, ADR-0004) unless stated.

## 1. Instruction boundary verification (Stage 28)
Six independent checks on the 12 code regions (3,369 instructions, 6,927 bytes); all pass (F-098):
| # | Check | Result |
|---|---|---|
| 1 | Partition: every byte of every code region belongs to exactly one instruction; no illegal opcode, no `BRK` | 3,369 instructions, 6,927 bytes |
| 2 | cc65's `da65` (a decoder independent of mine) gives identical address, length and bytes for every instruction | all 3,369 compared one by one (not only counts as in Step 10) |
| 3 | Every branch, `JMP` and `JSR` target is the first byte of an instruction inside a code region | 845 targets |
| 4 | Flow: every code region ends in `JMP`, `RTS` or `RTI`; no instruction falls through into data | holds |
| 5 | Operands: every absolute operand lies in RAM, the program window or the GTIA/ANTIC/POKEY ranges; no write into the program window or firmware area; no use of unused hardware register offsets | RAM 238, program window 90, GTIA 42, ANTIC 28, POKEY 42, firmware 0 |
| 6 | Entry vector and the 5 handler seeds are instruction starts | holds |
The verifier detects injected faults (T-065): a shifted region boundary, a region truncated before its terminator, a code region relabelled as data (targets then hit non-code), and a data region claimed as code (illegal opcodes) are all reported.
**What this does and does not establish:** it shows internal consistency of the code regions and agreement of two decoders. That the bytes in the code regions really are executed as instructions comes from the tracing (each instruction was reached by following control flow from the entry point and the handlers).

## 2. Data refinement (Stage 29)
New methods (F-101, F-102):
- **Loop-bound extents** (`tools/table_extents.py`): `LDX/LDY #n ... table,X/Y ... DEX/DEY ... BPL/BNE` reads `n+1` (or `n`) entries. 21 tables get an exact size, checked against known content: the strings come out at the lengths of their texts (10 bytes for "HIGH SCORE", 11 for "PLAYER GAME", 16 for "PRESS 1-2 PLAYER", 16 for "PRESS GAME LEVEL", 9 for "PLAY GAME", 20 for "TO CHANGE DIFFICULTY"), the display-list template is 29 bytes (ends in its JVB), the glyph block 32 bytes = 4 glyphs.
- **Pointer tables:** consecutive words that point into the program window are pointer tables; the blocks they point to are as long as the spacing to the next block (the last block is capped, status `inferred`).

| Table | Entries | Blocks |
|---|---|---|
| `$9BA8` (file `0x3BA8`) | 5 | `$9B2C` (10 bytes), `$9B36` (20), `$9B4A` (20), `$9B5E` (23), `$9B75` (19); the table ends exactly where the 20-byte block at `$9BB2` begins, which supports the entry count |
| `$9D03` (`0x3D03`) | 4 | `$9C52`, `$9C5E`, `$9C6A`, `$9C76`, 12 bytes apart |
| `$760E` (`0x160E`) | 10 words (6 distinct blocks) | `$7622`, `$7648`, `$766E` (38 bytes each), `$7694`, `$7709` (117 each), `$777E` (117, capped at the following fill run: 41 bytes in the database) |
**Shape records (F-103, Hypothesis, strong):** the 16-byte copies at `$9C3A` and `$9C46` and the pointer table `$9D03` describe one series of six records, 12 bytes apart (`$9C3A`, `$9C46`, `$9C52`, `$9C5E`, `$9C6A`, `$9C76`), each read as a 16-byte window (so neighbouring windows overlap by 4 bytes).
**Bitmap-like blocks (F-105, Hypothesis):** the blocks pointed to from `$760E` contain symmetric bit patterns (`01 03 07 0F 1F 3F 7F FF ...`), like round sprite or large-graphics shapes.

## 3. Region database after this step (83 regions; F-104)
| Class | Bytes | Share | Regions |
|---|---|---|---|
| code | 6,927 | 42.3% | 12 |
| unused (`FF`) | 4,096 | 25.0% | 1 |
| unclassified data | **1,234** | 7.5% | 18 (was 1,891 in 13) |
| zero fill | 1,021 | 6.2% | 5 |
| compressed data | 997 | 6.1% | 3 |
| character set | 736 | 4.5% | 1 |
| pointed blocks | 494 | 3.0% | 8 |
| sound data | 236 | 1.4% | 1 |
| strings | 130 | 0.8% | 9 |
| display lists | 104 | 0.6% | 4 |
| text (rest of the message block) | 87 | 0.5% | 3 |
| dictionary | 63 | 0.4% | 1 |
| shape blocks, pointer tables, FF fill, glyph data, sprite data, header, parameter blocks, compare tables, palettes, CHBASE table | 5 to 44 each | 0.0% to 0.3% | |
(The database also records for every unclassified region the referenced base addresses and an upper bound for each table's size, `upper_bound_size`.) The source's region comments now carry the finer classes; the bit-exact gate still passes (T-066).

## 4. What remains unclassified (18 regions, 1,234 bytes)
Referenced by code but with extents not derivable from loop bounds (index comes from a variable): `0x156B-0x15F4` (138: sprite index table and shape data), `0x17CA-0x1939` (368, with the 24-byte colour table at `0x1922`), `0x3AD4-0x3B2B` (88: 7 columns x 4 rows of parameters), `0x3C82-0x3D02` (129: two 64-entry frequency tables), `0x3D0B-0x3D74` (106), `0x3416-0x34AF` (154), `0x3290-0x32C1` (50), `0x38B1-0x38CC` and `0x3954-0x3971` (compare tables), `0x3C21-0x3C39`, `0x3B98-0x3BA7`, and several small tables (`0x2BE1`, `0x37AD`, `0x3852`, `0x39FD`).
**Not referenced by reached code:** `0x2000-0x2002` (3 bytes `4A 4A 48`), `0x1701-0x1708` (8 bytes, the start of a bitmap block that begins earlier), `0x3BDA-0x3C10` (55 bytes: lists of coordinates or offsets terminated by `FF`, e.g. `7C FF 58 7C 9E FF ...`; probably read through computed pointers), and the remaining text-block bytes (`0x3DE7-0x3DF8` with a rising sequence `3A 3C 3E 3E 40 40 44 44 ...`, `0x3E9B-0x3EDE`).

## 5. Limitations and open questions
1. Table sizes derived from loop bounds assume the loop reads the whole table; a table could be longer (a block that is only partly read). The "upper bound" in the database limits this where another reference follows.
2. The code/data boundary is established by tracing; code reached only through paths the tracer cannot see would be classified as data. Two heuristic scans found none (F-079); dynamic traces (Stage 53) will settle it.
3. The unclassified remainder needs run-time information (which index values occur): Stage 49 (lookup tables) and the dynamic phase.
