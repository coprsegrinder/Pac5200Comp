# Lookup tables (Stage 49)

Tool: `python -I tools/tables.py` (report; writes `tables.csv` locally), `--check` (14 invariants), `--doc` (the table in the appendix). Builds on `docs/arrays-and-structures.md` (index domains), `docs/pointers.md` (pointer tables, ROM-to-RAM copies), `docs/data-classification.md` (the first data classes of Step 16) and the local region database. Static analysis of the reached code plus runs in the 6502 simulator. Addresses are program addresses (ADR-0004). The tables are listed by address, format and role; their **contents** (bitmaps, texts, sound values) are not copied into the project (ADR-0001).

## 1. Method (F-189)
- **References.** Every instruction that reads the cartridge ROM through an address is a data reference (90 indexed reads; none is a direct absolute read of a table). The loaded byte is followed for up to three instructions to find its use: stored to a hardware register (13 references), copied to a RAM variable or area (47), compared (14), added or subtracted (1), used as an index or offset (3), masked (2), written through a pointer (5), kept in a register (5).
- **Extents** come from, in this order: the length of the copy loop (18 blocks), the index domain of `tools/arrays.py` (4), the spacing of a pointer table (3), a record table found by its end-offset index (1), and the distance to the next referenced address.
- **Coverage.** The 109 table blocks cover **all 4,281 data bytes** of the region database (no block overlaps code or another block). **4,131 bytes (96%) have a known format and role**; 150 bytes in seven blocks do not (section 4). Of the 1,234 bytes that Step 16 left as "unclassified data", 1,084 now have a format and role.
- **Dynamic test (F-189).** Every function was run with random inputs; all 1,419 reads of table bytes through an index with a caller-independent domain fall inside the block assigned to the table (T-136). One apparent exception is explained: decoder B can index its dictionary with 63, which never occurs in the real streams (all entries 0-62 are used).

## 2. Tables identified by their use (F-190 to F-195)
| Table | Format | Role | Evidence |
|---|---|---|---|
| `RowAddrLo/Hi` `$9290`, `$92A9` | 25 + 25 bytes | start address of each 40-byte screen row (`$0C00 + 40 x row`) | F-176 |
| `JunctionTable` `$9416` | 10 rows x 16 bytes, 10 used (154 bytes) | **maze junction grid**: allowed directions at each grid point (bits 0-3, bit 7 = restricted for ghosts) | read by `$93CF`; the routine was run for all 100 grid points (Step 27, F-199) |
| `GridY` `$9BC6`, `GridX` `$9BD0` | 10 + 10 coordinates, ascending | vertical (`$2C-$C4`) and horizontal (`$3A-$BE`) coordinates of the grid points | `$93CF` matches `ActorY`/`ActorX` against them |
| `GhostCornerTargets` `$9D19` | 4 x (x, y) | home position of each ghost: exactly the four corners of the junction grid | checked from the bytes (T-135) |
| `SetupRecordIndex` `$756B`, `SetupRecords` `$7571` | 6 end offsets (`22 x (i+1) - 1`); 6 records of 22 bytes | screen set-up parameters copied to `PmMissiles+0..$15` by `$7200`; the last word of a record points into the tile lists below | progression verified on the bytes; copy loop of 22 bytes |
| tile lists `$77F3`, `$780B`, `$7823`, `$783B`, `$787A` | lists of small codes (24, 24, 24, 63, 168 bytes) | reached through the last word of a record; codes such as `$01 $10 $14 $02 $11 $15 ...` look like glyph numbers of a screen layout (Hypothesis) | record pointers |
| `LevelParams` `$9AD4` | 7 columns x 4 rows | per-level parameters: row from `$E6`, column *j* copied to `$57 + j` by `$8DBB` | code `$8DD0-$8DF0` |
| `ActorInitBlock` `$9BB2` | 20 bytes | initial `$5E-$71` block (F-184) | copy loop |
| `SoundRecords` `$7EE0` | 59 records of 4 bytes | AUDF1, AUDC1, AUDF2, AUDC2 for the sound sequencer, one record every fifth call of `$73E3` | verified in the simulator (F-198) |
| `FrequencyTableA/B` `$9C83`, `$9CC3` | 64 bytes each | frequency values for AUDF1 and AUDF2 (sound effects, `$87D3`) | stores to the audio registers |
| `$9D0B`, `$9D12` | 7 bytes each, ending in 0 | falling and rising frequency sweep read by `$90C8` | code |
| `PlayfieldColours` `$7922` | 6 rows x 4 colours, as four columns of 6 | colours loaded into `COLPF0-3` by the display-list handler `$751C` | F-087 |
| `ChBaseTable` `$9DBE` | 5 bytes | character-set base for each display-list interrupt step | F-106, F-155 |
| palettes `$9C11` (8), `$9C19` (4), `$9C1D` (4) | colour bytes | copied to `PCOLR0-3`+, `COLOR0-3`, `DliColour2..` | copy loops |
| `DlRamTemplate` `$754E`, display lists `$865F`, `$9EDF`, `$9F01` | ANTIC instructions | display lists | Step 14 |
| word tables `$9BA8` (5), `$9D03` (4), `$760E` (10) | 16-bit addresses | sprite frames, 12-byte records, animation data | `docs/pointers.md` |
| pointed blocks `$7622`...`$7709`, `$9B2C`...`$9B75`, `$9C52`...`$9C76` | bitmap rows | sprite images (ROM data only; not reproduced here) | bytes are 8-pixel-wide bit patterns |
| text blocks (`$9DB4`, `$9DC3`, `$9DD7`, `$9DE7`, `$9DEB`, `$9E7B`, `$9E8B`, `$9E9B`-`$9EC5`, `$9F24`-`$9F4F`) | screen codes, 4-26 bytes | messages copied to the score line and `GameScreen` | copy loops |
| `RomFont` `$7C00`, `RamFontGlyphs` `$9E5B` | 8-byte glyphs | character sets | Step 14 |
| `DecoderBDictionary` `$9D75`, three packed streams | 63 bytes; 478, 421 and 98 bytes | decoder data | F-084 |
| `$8BE1`, `$9852`, `$98B1`-`$98CC`, `$9954`, `$9963`, `$99FD`, `$97AD`, `$9B98`, `$9D40`... | 4-31 bytes | small compare, mask, add and parameter tables of `$8BB9`, `$97B4`, `$985B`, `$9921`, `$99E2`, `$9786` (values compared with sprite positions and counters) | the exact meaning of each needs the game logic (Phase VII) |

**Code read as data (F-191).** `$9A4D` executes `LDA Start,Y` with Y = the hardware random number: the program uses its own start-up code as a table of 256 pseudo-random bytes. This is the only data reference that points into code, and it is why a reimplementation must keep these 256 bytes or an equivalent table (`rom[$8386 .. $8485]`).

**Junction grid and corners (F-192).** `GridY` and `GridX` are strictly ascending; `GhostCornerTargets` is exactly the set of corners `{min, max}` of both lists; the junction table has zero in columns 10-15 of every row and only direction-mask values. These properties hold for the bytes of the ROM and make the reading of `$93CF` a checked fact.

**Level parameters (F-193).** The 4 x 7 table is selected by a row index (`$E6`) and delivers seven values to `$57-$5D` at the start of each screen; the values `$F9 $F9 $FA $FA ...` (signed small numbers), `$FF $01 $03 $03` and `$00 $02 $04 $04` look like per-level speeds and offsets (Hypothesis).

**Set-up records (F-195).** A record is 22 bytes: it is copied to the missile area parameters (`PmMissiles+0..$15`) by `$7200`, selected by `$04C0` (0-5); the last word is an address into the tile lists. Records 0 and 2 share one list (`$780B`).

## 3. Verification (T-135 to T-137)
- **Invariants** (`--check`, 14): no block overlaps code or another block; the blocks cover all region-database data bytes; known tables have the extent given by their loop or record count (`$754E` 29, `$7EE0` 236, `$9BB2` 20, `$9BC6` 10, `$9BD0` 10, `$9C19` 4, `$9C1D` 4); the row tables are two separate 25-byte blocks; the sound block is 59 records; every data reference lies in a block (the one exception is the read of code at `$8386`); the junction coordinates are ascending and the corner table equals the corners of the grid; the junction table has the stated shape; the dynamic test; two mutation tests.
- **Mutation tests (T-137):** shortening the compare loop of `$93CF` (`LDY #$09` to `#$07`) changes the extent of the `$9BC6` table; shortening the copy loop of `$8DBB` changes the extent of the `$9BB2` block.
- **Corrected during the work (T-140):** the first run split the sound records, word tables and record fields into many blocks (references to a field cut the block); the six-record index table was not recognised until the copy pattern `LDA table,X / TAY / LDX #n / LDA block,Y` was matched; the dictionary index 63 appeared as an overrun.

## 4. Open questions
1. 150 bytes in seven blocks have no known role: `$7701` (8), `$77CA` (41, a pointer word and a bitmap), `$8000` (3: the bytes before the first stream), `$9BDA` (55: looks like several lists of coordinates ending in `$FF`), `$9C24` (3), `$9C82` (1), `$9D41` (39: lists of small numbers ending in 0).
2. The meaning of the small compare tables, the level parameters and the tile lists needs the game logic (Phase VII).
3. The sprite images and texts are classified, not decoded; extraction for the port happens in Phase IX under ADR-0001.

## Appendix: all table blocks (generated by `python -I tools/tables.py --doc`)

| Address | Bytes | Class | Extent from | Role | Used by |
|---|---|---|---|---|---|
| `$754E-$756A` | 29 | display_list | copy loop | ANTIC instructions: display list | `$7200` |
| `$756B-$7570` | 6 | data_unclassified | next reference | 6 end offsets: index of the six 22-byte records at $7571 (entry i = 22 x (i + 1) - 1), chosen by $04C0 in $7200 | `$7200` |
| `$7571-$75F4` | 132 | data_unclassified | record table | 6 records of 22 bytes: screen set-up records copied to PmMissiles+0..$15 by $7200 (the last two bytes of a record are an address in $78xx) | `$7200` |
| `$75F5-$760D` | 25 | sprite_data | copy loop | bitmap rows: sprite image | `$7200` |
| `$760E-$7621` | 20 | pointer_table | word table | 16-bit addresses: address table | `$746D` |
| `$7622-$7693` | 114 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$7694-$76E9` | 86 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$7701-$7708` | 8 | data_unclassified | next reference | bytes: no direct reference (reached through a neighbour or a pointer) | - |
| `$7709-$777D` | 117 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$777E-$77A6` | 41 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$77CA-$77F2` | 41 | data_unclassified | next reference | bytes: no direct reference (reached through a neighbour or a pointer) | - |
| `$77F3-$780A` | 24 | data_unclassified | next reference | small codes: list reached through the last word of a SetupRecords entry (Hypothesis: glyph numbers of a screen layout) | - |
| `$780B-$7822` | 24 | data_unclassified | next reference | small codes: list reached through the last word of a SetupRecords entry (Hypothesis: glyph numbers of a screen layout) | - |
| `$7823-$783A` | 24 | data_unclassified | next reference | small codes: list reached through the last word of a SetupRecords entry (Hypothesis: glyph numbers of a screen layout) | - |
| `$783B-$7879` | 63 | data_unclassified | next reference | small codes: list reached through the last word of a SetupRecords entry (Hypothesis: glyph numbers of a screen layout) | - |
| `$787A-$7921` | 168 | data_unclassified | next reference | small codes: list reached through the last word of a SetupRecords entry (Hypothesis: glyph numbers of a screen layout) | - |
| `$7922-$7927` | 6 | data_unclassified | next reference | bytes: values for COLPF0 | `$751C` |
| `$7928-$792D` | 6 | data_unclassified | next reference | bytes: values for COLPF1 | `$751C` |
| `$792E-$7933` | 6 | data_unclassified | next reference | bytes: values for COLPF2 | `$751C` |
| `$7934-$7939` | 6 | data_unclassified | next reference | bytes: values for COLPF3 | `$751C` |
| `$7C00-$7EDF` | 736 | charset | next reference | 8-byte glyphs: character-set graphics | - |
| `$7EE0-$7FCB` | 236 | sound_data | next reference | 4-byte records: sound sequence (AUDF1, AUDC1, AUDF2, AUDC2) | `$73E3` |
| `$8000-$8002` | 3 | data_unclassified | next reference | bytes: no direct reference (reached through a neighbour or a pointer) | - |
| `$8003-$81E0` | 478 | compressed_data | next reference | compressed stream: unpacked by a decoder | - |
| `$81E1-$8385` | 421 | compressed_data | next reference | compressed stream: unpacked by a decoder | - |
| `$865F-$8664` | 6 | display_list | next reference | ANTIC instructions: display list | - |
| `$8BE1-$8BEB` | 11 | data_unclassified | next reference | bytes: values for AUDC4 | `$8BB9` |
| `$9290-$92A8` | 25 | data_unclassified | next reference | 25 low bytes: row table, low bytes: row n of ScreenBuf starts at $0C00 + 40 x n | `$9224` |
| `$92A9-$92C1` | 25 | data_unclassified | next reference | 25 high bytes: row table, high bytes | `$9224` |
| `$9416-$94AF` | 154 | data_unclassified | next reference | grid of 10 rows x 16 bytes (10 used): maze junction table: direction mask at row = index of ActorY in $9BC6, column = index of ActorX in $9BD0 (read by $93CF) | `$93CF` |
| `$97AD-$97B3` | 7 | data_unclassified | next reference | bytes: values compared with a variable | `$9786` |
| `$9852-$985A` | 9 | data_unclassified | next reference | bytes: bit masks | `$97B4` |
| `$98B1-$98B4` | 4 | data_unclassified | next reference | bytes: values compared with a variable | `$985B` |
| `$98B5-$98B8` | 4 | data_unclassified | next reference | bytes: values compared with a variable | `$985B` |
| `$98B9-$98BC` | 4 | data_unclassified | next reference | bytes: values compared with a variable | `$985B` |
| `$98BD-$98C0` | 4 | data_unclassified | next reference | bytes: values compared with a variable | `$985B` |
| `$98C1-$98C4` | 4 | data_unclassified | next reference | bytes: values compared with a variable | `$985B` |
| `$98C5-$98C8` | 4 | data_unclassified | next reference | bytes: values compared with a variable | `$985B` |
| `$98C9-$98CC` | 4 | data_unclassified | next reference | bytes: values compared with a variable | `$985B` |
| `$9954-$9962` | 15 | data_unclassified | next reference | bytes: values compared with a variable | `$9921` |
| `$9963-$9971` | 15 | data_unclassified | next reference | bytes: values compared with a variable | `$9921` |
| `$99FD-$9A05` | 9 | data_unclassified | next reference | bytes: values added or subtracted | `$99E2` |
| `$9AD4-$9AD7` | 4 | data_unclassified | next reference | 7 columns x 4 rows: per-level parameters: row from $E6, column j copied to $57+j by $8DBB (columns at $9AD4, $9AD8, ... $9AEC) | `$8DBB` |
| `$9AD8-$9ADB` | 4 | data_unclassified | next reference | bytes: values copied to $0058 | `$8DBB` |
| `$9ADC-$9ADF` | 4 | data_unclassified | next reference | bytes: values copied to $0059 | `$8DBB` |
| `$9AE0-$9AE3` | 4 | data_unclassified | next reference | bytes: values copied to $005A | `$8DBB` |
| `$9AE4-$9AE7` | 4 | data_unclassified | next reference | bytes: values copied to $005B | `$8DBB` |
| `$9AE8-$9AEB` | 4 | data_unclassified | next reference | bytes: values copied to $005C | `$8DBB` |
| `$9AEC-$9B2B` | 64 | data_unclassified | next reference | bytes: values copied to $005D | `$8DBB` |
| `$9B2C-$9B35` | 10 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9B36-$9B49` | 20 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9B4A-$9B5D` | 20 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9B5E-$9B74` | 23 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9B75-$9B87` | 19 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9B88-$9B97` | 16 | shape_block | index domain | bitmap rows: sprite image | `$87D3` |
| `$9B98-$9B99` | 2 | data_unclassified | next reference | bytes: values compared with a variable | `$917C` |
| `$9B9A-$9BA7` | 14 | data_unclassified | next reference | bytes: data copied through a pointer | `$87D3` |
| `$9BA8-$9BB1` | 10 | pointer_table | word table | 16-bit addresses: address table | `$917C` |
| `$9BB2-$9BC5` | 20 | param_block | copy loop | bytes: values copied to $005E | `$8DBB` |
| `$9BC6-$9BCF` | 10 | compare_table | index domain | 10 coordinates: vertical coordinates of the junction grid ($2C-$C4) | `$93CF` |
| `$9BD0-$9BD9` | 10 | compare_table | index domain | 10 coordinates: horizontal coordinates of the junction grid ($3A-$BE) | `$93CF` |
| `$9BDA-$9C10` | 55 | data_unclassified | next reference | bytes: no direct reference (reached through a neighbour or a pointer) | - |
| `$9C11-$9C18` | 8 | palette | copy loop | bytes: values copied to PCOLR0 | `$8F5F` `$9117` `$967B` |
| `$9C19-$9C1C` | 4 | palette | copy loop | bytes: values copied to COLOR0 | `$8665` |
| `$9C1D-$9C20` | 4 | param_block | copy loop | bytes: values copied to DliColour2 | `$8497` |
| `$9C21-$9C23` | 3 | data_unclassified | copy loop | bytes: values copied to $00A9 | `$8E44` |
| `$9C24-$9C26` | 3 | data_unclassified | remainder | bytes: no direct reference (reached through a neighbour or a pointer) | - |
| `$9C27-$9C39` | 19 | data_unclassified | next reference | bytes: values copied to $00DB | `$9224` |
| `$9C3A-$9C45` | 12 | shape_block | next reference | bitmap rows: sprite image | `$87D3` |
| `$9C46-$9C49` | 4 | shape_block | next reference | bitmap rows: sprite image | `$87D3` |
| `$9C4A-$9C51` | 8 | shape_block | next reference | bitmap rows: sprite image | - |
| `$9C52-$9C55` | 4 | shape_block | next reference | bitmap rows: sprite image | - |
| `$9C56-$9C5D` | 8 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9C5E-$9C69` | 12 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9C6A-$9C75` | 12 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9C76-$9C81` | 12 | pointed_block | next reference | bytes: block reached through a pointer table | - |
| `$9C82-$9C82` | 1 | data_unclassified | next reference | bytes: no direct reference (reached through a neighbour or a pointer) | - |
| `$9C83-$9CC2` | 64 | data_unclassified | next reference | 64 bytes: frequency values for AUDF1 (sound effects, read by $87D3) | `$87D3` |
| `$9CC3-$9D02` | 64 | data_unclassified | next reference | 64 bytes: frequency values for AUDF2 (sound effects, read by $87D3) | `$87D3` |
| `$9D03-$9D0A` | 8 | pointer_table | word table | 16-bit addresses: address table | `$87D3` |
| `$9D0B-$9D11` | 7 | data_unclassified | next reference | 7 bytes: falling frequency sweep for AUDF1 ending in 0 ($90C8) | `$90C8` |
| `$9D12-$9D18` | 7 | data_unclassified | next reference | 7 bytes: rising frequency sweep for AUDF1 ending in 0 ($90C8) | `$90C8` |
| `$9D19-$9D20` | 8 | data_unclassified | index domain | 4 x (x, y): target position of each of the four ghosts when it is not chasing: the four corners of the junction grid (read by $9A06) | `$9A06` |
| `$9D21-$9D3F` | 31 | data_unclassified | next reference | bytes: data copied through a pointer | `$8CB1` `$9538` |
| `$9D40-$9D40` | 1 | data_unclassified | copy loop | bytes: values copied to ScreenBuf+$1F1 | `$87D3` |
| `$9D41-$9D67` | 39 | data_unclassified | remainder | bytes: no direct reference (reached through a neighbour or a pointer) | - |
| `$9D68-$9D74` | 13 | data_unclassified | next reference | bytes: values used as an index or offset | `$87D3` |
| `$9D75-$9DB3` | 63 | dictionary | next reference | bytes: decoder dictionary | `$86CC` |
| `$9DB4-$9DBD` | 10 | string | copy loop | screen codes: text for the screen | `$8391` |
| `$9DBE-$9DC2` | 5 | table | next reference | bytes: values for WSYNC | `$85A2` |
| `$9DC3-$9DD6` | 20 | string | copy loop | screen codes: text for the screen | `$8719` |
| `$9DD7-$9DE6` | 16 | string | copy loop | screen codes: text for the screen | `$8719` |
| `$9DE7-$9DEA` | 4 | text | next reference | screen codes: text for the screen | - |
| `$9DEB-$9DF8` | 14 | text | next reference | screen codes: text for the screen | `$8719` |
| `$9DF9-$9E5A` | 98 | compressed_data | next reference | compressed stream: unpacked by a decoder | - |
| `$9E5B-$9E7A` | 32 | glyph_data | copy loop | 8-byte glyphs: character-set graphics | `$8391` |
| `$9E7B-$9E8A` | 16 | string | copy loop | screen codes: text for the screen | `$9786` |
| `$9E8B-$9E9A` | 16 | string | copy loop | screen codes: text for the screen | `$9786` |
| `$9E9B-$9EA3` | 9 | text | next reference | screen codes: text for the screen | `$9224` `$985B` |
| `$9EA4-$9EB6` | 19 | text | next reference | screen codes: text for the screen | `$8F5F` |
| `$9EB7-$9EC4` | 14 | text | next reference | screen codes: text for the screen | `$87D3` |
| `$9EC5-$9EDE` | 26 | text | next reference | screen codes: text for the screen | `$87D3` |
| `$9EDF-$9F00` | 34 | display_list | next reference | ANTIC instructions: display list | - |
| `$9F01-$9F23` | 35 | display_list | next reference | ANTIC instructions: display list | - |
| `$9F24-$9F2E` | 11 | string | copy loop | screen codes: text for the screen | `$8719` |
| `$9F2F-$9F3E` | 16 | string | copy loop | screen codes: text for the screen | `$8719` |
| `$9F3F-$9F4E` | 16 | string | copy loop | screen codes: text for the screen | `$8719` |
| `$9F4F-$9F57` | 9 | string | copy loop | screen codes: text for the screen | `$8719` |
| `$9F58-$9F58` | 1 | text | next reference | screen codes: text for the screen | - |
