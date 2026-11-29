# Arrays and structures (Stages 47 and 48)

Tool: `python -I tools/arrays.py` (report; writes `arrays.csv` locally), `--check` (10 invariants), `--doc` (the tables in the appendix). Builds on `docs/variables.md` (the 34 table bases found in Step 24), `docs/pointers.md` (pointer blocks, ROM-to-RAM copies) and `docs/stack-and-memory.md`. Static value-set analysis of the reached code plus runs in the 6502 simulator (`tools/sim6502.py` now records every indexed access). Addresses are program addresses (ADR-0004).

## 1. Method (F-181)
- **Index domains.** A value-set analysis tracks the possible values of A, X and Y at every instruction: constants, loop counters (`DEX/BPL`, `INX/CPX/BNE`), refinement on conditional branches (`BEQ`, `BPL`, `BCC` after a compare), `AND` masks, shifts, additions with a known carry, transfers, variables that only ever hold constants (for example `CurrentPlayer`, which holds 0 and 1), and register values passed in by callers (joined over all call sites). A relation `X - Y` is kept so that two registers stepped in lock step (`INX` / `INY` with `CPY #6`) stay bounded. Constants stored through an array (for example the clear loops) are added to the variables they reach; variables reached by an unknown store are not treated as constants.
- **Result.** 445 indexed accesses (302 RAM, 101 ROM, 42 through a pointer): 300 have a bounded domain. 185 array bases: 94 RAM, 85 ROM, 6 pointers; 107 have an **exact extent** (every access bounded and independent of the caller), the others a lower bound ("at least n elements are used") or none.
- **Element size** is always one byte. 16-bit values appear as two arrays (low bytes and high bytes: the row table `$9290/$92A9`) or as interleaved word tables read with Y stepped twice (`$9BA8`, `$9D03`, `$760E`).
- **Dynamic test (F-181).** Every function was run with random inputs (12 trials, three RAM styles, the constant-valued variables set to values they can really hold); 131,603 indexed accesses whose domain does not depend on the caller were checked: **none lay outside its static domain** (T-129).

## 2. Arrays in RAM (Stage 47; F-182, F-186)
| Array | Elements | Used by | Meaning (evidence) |
|---|---|---|---|
| `$34`, `$36`, `$38`, `$3A`, `$3C`, `$3E` | 2 each | 5, 1, 9, 3, 4, 3 functions | six per-player fields, index = `CurrentPlayer` (a variable that only holds 0 and 1); `$34/$35` are set to 3 and `$38/$39` to `GameLevel` at the start of a game (`$8E07`, `$84AE`): `$34/$35` are the lives (confirmed by `AddScore`, F-196), `$36/$37` the extra-life flags, `$38/$39` the level (Hypothesis) |
| `$48` | 2 | 2 | a further per-player byte |
| `$63`, `$68`, `$6D` | 5 each | 12, 12, 10 | the five sprite objects, section 3 |
| `$72` | 6 | `$935C` | six bytes cleared and filled by the decimal routine: a 6-digit number (Hypothesis: the score being added) |
| `$A0`, `$A4` | 4 each | 5 and 5 | **ghost target positions** (x and y per ghost 0-3), set by `$9A06` (confirmed in Step 27, F-197; the Step 26 reading as limits is superseded) |
| `$AC` | at least 4 | 14 | the ghost mode per index 0-3 (F-197) (compared with `$82`, `$02` in `$9A06`; filled with `$02` by `$8F5F`): the largest user of any array |
| `$28` | 32 | start | the per-game clear block `$28-$47` (not an array of objects) |
| `$5E` | 20 | `$8DBB` | the block copied from ROM `$9BB2`, section 3 |
| `ScoreLine` runs | 6 digits | `$8B23`, `$935C` | three 6-digit score fields: `$202A` (via X = `$2A`), high score `$2039` (the table `ScoreLine+$39,Y`) and `$2047` (X = `$47`); the main loop calls `$8B23` once for X = `$2A` and once for X = `$47`, which compares the player's score with the high score digit by digit and copies it when it is larger. The clear routines `$8696`/`$86B2` clear 7 bytes at `$202A` and `$2047` |
| `DlRam` and the fixed blocks | 29, 32, 10 ... | start-up and screen set-up | the RAM display list (29 bytes), the `$0400-$041F` clear block and the sprite parameter blocks |
| `PmMissiles+$5/$7/$9/$B` | 2 each | `$7200` | per-player missile parameters |
The full list with index values is in the appendix.

**Buffers.** `ScreenBuf` is organised in rows of 40 bytes; the 25-entry table gives each row's start (`$0C00 + 40 x row`) and `$9224` turns a row number into the pointer `$5E`. `GameScreen` has rows of 20 bytes (mode 6/7 text). The score line has two 40-byte rows. These row sizes agree with the display lists (Step 14).

**Pointer blocks (bytes accessed through `(zp),Y` per set-up):** `$40` 18, `$42` 16, `$44` (InPtr) 16, `OutPtr` 21, `$4C` 16 (16 rows of a sprite image or text; `$5E` depends on the caller).

## 3. Structures (Stage 48; F-183 to F-185)
The program uses **structure of arrays**: one array per field, all indexed by the object number (never a record with the fields side by side), except the score digits. Three groups were found:
| Structure | Elements | Fields (zero-page base) | Initial values |
|---|---|---|---|
| Per-player record | 2 | `$34`, `$36`, `$38`, `$3A`, `$3C`, `$3E` (6 fields); a seventh at `$48` | not set by a ROM block (the code writes `$34/$35` = 3 and `$38/$39` = `GameLevel`) |
| Sprite object ("actor") | 5 | `$63` vertical position, `$68` horizontal position, `$6D` a small code | y: `$64 $74 $74 $74 $A4`; x: `$7C $7C $70 $88 $7C`; code: `$04 $02 $01 $01 $04` (copied from ROM `$9BB2` by `$8DF6`) |
| Limits | 4 | `$A0`, `$A4` | set by `$967B`, `$95A8` |
**Sprite objects (F-183).** `$68[i]` is stored to `HPOSP0 + i` at `$9767` (the only array found that feeds a hardware register directly), and `$63[i]` is the low byte of the pointer that receives the object's image in player memory page `$24 + i` (the routine `$96FC` computes `OutPtr = ($63,X)` with the high byte `$24 + X`): so object *i* is hardware player *i*, `$63` is its vertical position (an offset in the 256-line page) and `$68` its horizontal position. This is confirmed by the code and gives the two names `ActorY` and `ActorX` (F-185). The initial positions look like the classic layout: objects 0-3 near the centre (y = `$64` for object 0, `$74` for the three others: inside a box; x = `$7C`, `$7C`, `$70`, `$88`), object 4 at the bottom centre (y = `$A4`, x = `$7C`): **object 4 is very probably the player's character and objects 0-3 the four ghosts** (Hypothesis, strong). The routine `$8B45` loops over all five (`X = 4` down to 0) and tests `$63[i]` against `$74`; `$888D` compares `ActorX+4` with `ActorX,X`.

**Zero-page block `$5E-$71` (F-184).** 20 bytes copied from ROM `$9BB2` at every screen start: pointer `$5E/$5F` = `$0E93`, three bytes `$60-$62` (`$02 $A6 $7A`), then the three 5-element fields at `$63`, `$68`, `$6D`. The block is one initialised record array: a reimplementation should treat it as a structure `{pointer, 3 bytes, Actor[5]}` initialised from constants at each screen start.

**Score fields (F-186).** Three 6-byte digit strings in the score line: player 1 `$202A`, high score `$2039`, player 2 `$2047` (labels are a Hypothesis; the high-score role follows from `$8B23`, which copies a score into `ScoreLine+$39` when it is larger). `$935C` (the only routine using decimal mode) works on the six bytes at `$72-$77` and writes into the score line: probably the addition of points to a score (Hypothesis; later stages will confirm).

**Adjacent ROM blocks.** The tool also reports equal-length ROM blocks that follow each other (`$9BC6/$9BD0` 10 bytes, `$9C19/$9C1D` 4 bytes, `$9E7B/$9E8B` and `$9F2F/$9F3F` 16 bytes). They are consecutive messages or parameter rows copied by separate loops, not columns of one table.

## 4. Verification (T-128 to T-134)
- **Invariants** (`--check`, 10): the table at `$63` has index 4 as its largest (`$8B45`, X = 4 down to 0); the six per-player tables have two elements; the row tables are indexed by a computed register; the score line is used as two 6-byte instances at `$2A` and `$47`; most accesses have a domain (300 of 445); parallel-array groups of 2, 5 and 4 elements are found; the position array feeds `HPOSP0+i`; the dynamic index test; two mutation tests.
- **Mutation tests (T-130):** changing the loop bound `LDX #$04` of `$8B45` to `#$06` changes the extent of the `$63` table from 5 to 7; shortening the copy loop of `$8DBB` (`LDX #$13` to `#$10`) changes the extent of the `$5E` block from 20 to 17.
- **Corrected during the work (T-131):** the carry flag after `LSR` was treated as a compare result and gave an empty domain; variables reached by an indexed store (the `$5E` block copy) were taken as constants; the random RAM of the dynamic test violated the program's own invariant that `CurrentPlayer` is 0 or 1; two registers stepped in lock step needed a relation to stay bounded; an upper limit on set sizes made loops over 256 values useless.

## 5. Limits and open questions
1. 78 of 185 array bases have no exact extent (indexes that depend on data read at run time or on the callers' variables).
2. The field meanings of `$6D`, `$A0/$A4`, `$AC`, `$72` and the per-player fields are hypotheses; Stage 49 (data classification of tables) and the code reconstruction phases will settle them.
3. The ghost/player identification of the five objects rests on the initial positions and the loop over all five; the emulator (Phase VI) can confirm it by watching the sprites.
4. ROM tables are listed with their access extents only; their contents are classified in Step 27 (Stage 49).

## Appendix: arrays found (generated by `python -I tools/arrays.py --doc`)

### RAM and zero-page arrays
| Base | Name | Extent | Index values | Functions | Reads | Writes |
|---|---|---|---|---|---|---|
| `$0000` | `POKMSK` | 256 | $20..$FF (224 values) | 2 | 0 | 2 |
| `$0008` | `PCOLR0` | >=8 | $00,$01,$02,$03,$04,$05,$06,$07 | 5 | 1 | 6 |
| `$000C` | `COLOR0` | 4 | $00,$01,$02,$03 | 1 | 0 | 1 |
| `$0011` | `PADDL0` | 3 | $00,$02 | 1 | 11 | 0 |
| `$0012` | `PADDL1` | 3 | $00,$02 | 1 | 8 | 0 |
| `$0028` |  | 32 | $00..$1F (32 values) | 1 | 0 | 1 |
| `$0034` |  | 2 | $00,$01 | 5 | 2 | 3 |
| `$0036` |  | 2 | $00,$01 | 1 | 1 | 1 |
| `$0038` |  | 2 | $00,$01 | 9 | 10 | 1 |
| `$003A` |  | 2 | $00,$01 | 3 | 2 | 2 |
| `$003C` |  | 2 | $00,$01 | 4 | 3 | 2 |
| `$003E` |  | 2 | $00,$01 | 3 | 2 | 2 |
| `$0048` |  | 2 | $00,$01 | 2 | 1 | 2 |
| `$004E` |  | ? | ? | 1 | 2 | 4 |
| `$0053` | `DliColour2` | 4 | $00,$01,$02,$03 | 1 | 0 | 1 |
| `$0057` |  | ? | ? | 1 | 1 | 0 |
| `$005E` |  | 20 | $00..$13 (20 values) | 1 | 0 | 1 |
| `$0063` | `ActorY` | >=5 | $00,$01,$02,$03,$04 | 12 | 19 | 2 |
| `$0068` | `ActorX` | >=5 | $00,$01,$02,$03,$04 | 12 | 17 | 4 |
| `$006D` |  | >=5 | $00,$01,$02,$03,$04 | 10 | 11 | 7 |
| `$0072` |  | 6 | $00,$01,$02,$03,$04,$05 | 1 | 1 | 1 |
| `$008E` |  | ? | ? | 1 | 1 | 2 |
| `$00A0` |  | >=4 | $00,$01,$02,$03 | 5 | 3 | 5 |
| `$00A4` |  | >=4 | $00,$01,$02,$03 | 5 | 3 | 4 |
| `$00A8` |  | ? | ? | 1 | 1 | 1 |
| `$00A9` |  | 3 | $00,$01,$02 | 1 | 0 | 1 |
| `$00AC` |  | >=4 | $00,$01,$02,$03 | 14 | 25 | 6 |
| `$00B4` |  | ? | ? | 1 | 2 | 1 |
| `$00B8` |  | ? | ? | 1 | 2 | 1 |
| `$0400` |  | 32 | $00..$1F (32 values) | 1 | 0 | 1 |
| `$0403` |  | 10 | $00..$09 (10 values) | 1 | 0 | 1 |
| `$0412` |  | 10 | $00..$09 (10 values) | 1 | 0 | 1 |
| `$0480` | `DlRam` | 29 | $00..$1C (29 values) | 1 | 0 | 1 |
| `$0492` | `DlRam+$12` | 7 | $00,$03,$06 | 1 | 1 | 1 |
| `$0493` | `DlRam+$13` | 7 | $00,$03,$06 | 1 | 0 | 1 |
| `$0800` | `TitleMaster` | 256 | $00..$FF (256 values) | 1 | 1 | 0 |
| `$0900` | `TitleMaster+$100` | 256 | $00..$FF (256 values) | 1 | 1 | 0 |
| `$0A00` | `TitleMaster+$200` | 256 | $00..$FF (256 values) | 1 | 1 | 0 |
| `$0B00` | `TitleMaster+$300` | 256 | $00..$FF (256 values) | 1 | 1 | 0 |
| `$0C00` | `ScreenBuf` | 256 | $00..$FF (256 values) | 4 | 2 | 3 |
| `$0D00` | `ScreenBuf+$100` | 256 | $00..$FF (256 values) | 4 | 2 | 3 |
| `$0DED` | `ScreenBuf+$1ED` | 14 | $00..$0D (14 values) | 2 | 0 | 2 |
| `$0DEF` | `ScreenBuf+$1EF` | 10 | $00..$09 (10 values) | 1 | 0 | 1 |
| `$0DF1` | `ScreenBuf+$1F1` | 5 | $00,$01,$02,$03,$04 | 2 | 0 | 2 |
| `$0E00` | `ScreenBuf+$200` | 256 | $00..$FF (256 values) | 4 | 2 | 3 |
| `$0F00` | `ScreenBuf+$300` | 256 | $00..$FF (256 values) | 5 | 2 | 4 |
| `$0F86` | `ScreenBuf+$386` | 255 | $00..$FE (128 values) | 1 | 0 | 1 |
| `$0F87` | `ScreenBuf+$387` | 255 | $00..$FE (128 values) | 1 | 0 | 1 |
| `$1000` | `BackupA` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1100` | `BackupA+$100` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1200` | `BackupA+$200` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1300` | `BackupA+$300` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1400` | `BackupB` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1500` | `BackupB+$100` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1600` | `BackupB+$200` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1700` | `BackupB+$300` | 256 | $00..$FF (256 values) | 2 | 1 | 1 |
| `$1800` | `RamFontA` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$18A8` | `RamFontA+$A8` | 32 | $00..$1F (32 values) | 1 | 0 | 1 |
| `$1900` | `RamFontA+$100` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$1A00` | `RamFontA+$200` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$1B00` | `RamFontA+$300` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$1C00` | `GameScreen` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$1C18` | `GameScreen+$18` | 12 | $00..$0B (12 values) | 1 | 0 | 1 |
| `$1C2C` | `GameScreen+$2C` | 12 | $00..$0B (12 values) | 1 | 0 | 1 |
| `$1C56` | `GameScreen+$56` | 11 | $00..$0A (11 values) | 1 | 0 | 1 |
| `$1C7A` | `GameScreen+$7A` | 16 | $00..$0F (16 values) | 1 | 0 | 1 |
| `$1C93` | `GameScreen+$93` | 11 | $00..$0A (11 values) | 1 | 0 | 1 |
| `$1CF2` | `GameScreen+$F2` | 16 | $00..$0F (16 values) | 1 | 0 | 1 |
| `$1D00` | `GameScreen+$100` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$1D04` | `GameScreen+$104` | 20 | $00..$13 (20 values) | 1 | 0 | 1 |
| `$1D56` | `GameScreen+$156` | 16 | $00..$0F (16 values) | 2 | 0 | 2 |
| `$1D6D` | `GameScreen+$16D` | 16 | $00..$0F (16 values) | 2 | 0 | 2 |
| `$1FFF` |  | 77 | $2A..$4C (12 values) | 1 | 1 | 0 |
| `$2000` | `ScoreLine` | 256 | $00..$FF (250 values) | 3 | 3 | 2 |
| `$200F` | `ScoreLine+$F` | 10 | $00..$09 (10 values) | 1 | 0 | 1 |
| `$2020` | `ScoreLine+$20` | 7 | $00,$01,$02,$03,$04,$05,$06 | 1 | 0 | 1 |
| `$202A` | `ScoreLine+$2A` | 7 | $00,$01,$02,$03,$04,$05,$06 | 2 | 0 | 2 |
| `$2039` | `ScoreLine+$39` | 6 | $00,$01,$02,$03,$04,$05 | 2 | 1 | 2 |
| `$2047` | `ScoreLine+$47` | 7 | $00,$01,$02,$03,$04,$05,$06 | 2 | 0 | 2 |
| `$2300` | `PmMissiles` | 256 | $00..$FF (256 values) | 2 | 0 | 3 |
| `$2305` | `PmMissiles+$5` | 2 | $00,$01 | 1 | 1 | 0 |
| `$2307` | `PmMissiles+$7` | 2 | $00,$01 | 1 | 1 | 1 |
| `$2309` | `PmMissiles+$9` | 2 | $00,$01 | 1 | 1 | 2 |
| `$230B` | `PmMissiles+$B` | 2 | $00,$01 | 1 | 1 | 0 |
| `$2400` | `PmPlayer0` | >=256 | $00..$FF (256 values) | 2 | 0 | 2 |
| `$2450` | `PmPlayer0+$50` | ? | ? | 1 | 0 | 1 |
| `$24A0` | `PmPlayer0+$A0` | ? | ? | 1 | 0 | 1 |
| `$2500` | `PmPlayer1` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$2600` | `PmPlayer2` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$2700` | `PmPlayer3` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$3000` | `RamFontB` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$3100` | `RamFontB+$100` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$3200` | `RamFontB+$200` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |
| `$3300` | `RamFontB+$300` | 256 | $00..$FF (256 values) | 1 | 0 | 1 |

### ROM tables
| Base | Name | Extent | Index values | Functions |
|---|---|---|---|---|
| `$754E` | DlRamTemplate | 29 | $00..$1C (29 values) | 1 |
| `$756B` | SpriteIndexTable | ? | ? | 1 |
| `$7571` | SpriteIndexTable+$6 | ? | ? | 1 |
| `$75F5` | SpriteData_75F5 | 25 | $00..$18 (25 values) | 1 |
| `$760E` | PointerTable_760E | ? | ? | 1 |
| `$760F` | PointerTable_760E+$1 | ? | ? | 1 |
| `$761A` | PointerTable_760E+$C | ? | ? | 1 |
| `$761B` | PointerTable_760E+$D | ? | ? | 1 |
| `$7922` | PlayfieldColours | ? | ? | 1 |
| `$7928` | PlayfieldColours+$6 | ? | ? | 1 |
| `$792E` | PlayfieldColours+$C | ? | ? | 1 |
| `$7934` | PlayfieldColours+$12 | ? | ? | 1 |
| `$7EE0` | SoundRecords | ? | ? | 1 |
| `$7EE1` | SoundRecords+$1 | ? | ? | 1 |
| `$7EE2` | SoundRecords+$2 | ? | ? | 1 |
| `$7EE3` | SoundRecords+$3 | ? | ? | 1 |
| `$8386` | PackedStream2+$1A5 | ? | ? | 1 |
| `$8BE1` | ROM $8BE1 | ? | ? | 1 |
| `$9290` | ROM $9290 | ? | ? | 1 |
| `$92A9` | ROM $92A9 | ? | ? | 1 |
| `$9416` | ROM $9416 | ? | ? | 1 |
| `$97AD` | ROM $97AD | ? | ? | 1 |
| `$9852` | ROM $9852 | ? | ? | 1 |
| `$98B1` | ROM $98B1 | ? | ? | 1 |
| `$98B5` | ROM $98B5 | ? | ? | 1 |
| `$98B9` | ROM $98B9 | ? | ? | 1 |
| `$98BD` | ROM $98BD | ? | ? | 1 |
| `$98C1` | ROM $98C1 | ? | ? | 1 |
| `$98C5` | ROM $98C5 | ? | ? | 1 |
| `$98C9` | ROM $98C9 | ? | ? | 1 |
| `$9954` | ROM $9954 | ? | ? | 1 |
| `$9963` | ROM $9963 | ? | ? | 1 |
| `$99FD` | ROM $99FD | ? | ? | 1 |
| `$9AD4` | ROM $9AD4 | ? | ? | 1 |
| `$9AD8` | ROM $9AD8 | ? | ? | 1 |
| `$9ADC` | ROM $9ADC | ? | ? | 1 |
| `$9AE0` | ROM $9AE0 | ? | ? | 1 |
| `$9AE4` | ROM $9AE4 | ? | ? | 1 |
| `$9AE8` | ROM $9AE8 | ? | ? | 1 |
| `$9AEC` | ROM $9AEC | ? | ? | 1 |
| `$9B88` | ROM $9B88 | 16 | $00..$0F (16 values) | 1 |
| `$9B98` | ROM $9B98 | ? | ? | 1 |
| `$9B9A` | ROM $9B9A | ? | ? | 1 |
| `$9BA8` | PointerTable_9BA8 | 10 | $00..$09 (10 values) | 1 |
| `$9BB2` | PointerTable_9BA8+$A | 20 | $00..$13 (20 values) | 1 |
| `$9BC6` | PointerTable_9BA8+$1E | 10 | $00..$09 (10 values) | 1 |
| `$9BD0` | PointerTable_9BA8+$28 | 10 | $00..$09 (10 values) | 1 |
| `$9C11` | PaletteInit | ? | $00,$01,$02,$03,$04,$05,$06,$07 | 3 |
| `$9C19` | PaletteFour | 4 | $00,$01,$02,$03 | 1 |
| `$9C1D` | PaletteFour+$4 | 4 | $00,$01,$02,$03 | 1 |
| `$9C21` | PaletteFour+$8 | ? | ? | 1 |
| `$9C27` | PaletteFour+$E | ? | ? | 1 |
| `$9C3A` | PaletteFour+$21 | 16 | $00..$0F (16 values) | 1 |
| `$9C46` | PaletteFour+$2D | 16 | $00..$0F (16 values) | 1 |
| `$9C83` | FrequencyTableA | ? | ? | 1 |
| `$9CC3` | FrequencyTableB | ? | ? | 1 |
| `$9D03` | PointerTable_9D03 | ? | ? | 1 |
| `$9D0B` | PointerTable_9D03+$8 | ? | ? | 1 |
| `$9D12` | PointerTable_9D03+$F | ? | ? | 1 |
| `$9D19` | PointerTable_9D03+$16 | 8 | $00,$01,$02,$03,$04,$05,$06,$07 | 1 |
| `$9D21` | PointerTable_9D03+$1E | ? | $00..$FF (256 values) | 2 |
| `$9D40` | PointerTable_9D03+$3D | ? | ? | 1 |
| `$9D68` | PointerTable_9D03+$65 | ? | ? | 1 |
| `$9D75` | DecoderBDictionary | ? | $00..$3F (64 values) | 1 |
| `$9DB4` | DecoderBDictionary+$3F | 10 | $00..$09 (10 values) | 1 |
| `$9DBE` | ChBaseTable | ? | ? | 1 |
| `$9DC3` | ChBaseTable+$5 | 20 | $00..$13 (20 values) | 1 |
| `$9DD7` | ChBaseTable+$19 | 16 | $00..$0F (16 values) | 1 |
| `$9DEB` | ChBaseTable+$2D | ? | ? | 1 |
| `$9E5B` | RamFontGlyphs | 32 | $00..$1F (32 values) | 1 |
| `$9E7B` | RamFontGlyphs+$20 | 16 | $00..$0F (16 values) | 1 |
| `$9E8B` | RamFontGlyphs+$30 | 16 | $00..$0F (16 values) | 1 |
| `$9E9B` | RamFontGlyphs+$40 | ? | ? | 2 |
| `$9EA4` | RamFontGlyphs+$49 | ? | ? | 1 |
| `$9EB7` | RamFontGlyphs+$5C | ? | ? | 1 |
| `$9EC5` | RamFontGlyphs+$6A | ? | ? | 1 |
| `$9F24` | DisplayListTitle+$23 | 11 | $00..$0A (11 values) | 1 |
| `$9F2F` | DisplayListTitle+$2E | 16 | $00..$0F (16 values) | 1 |
| `$9F3F` | DisplayListTitle+$3E | 16 | $00..$0F (16 values) | 1 |
| `$9F4F` | DisplayListTitle+$4E | 9 | $00..$08 (9 values) | 1 |
| `$C000` | ROM $C000 | 8 | $00,$01,$02,$03,$04,$05,$06,$07 | 4 |
| `$C001` | ROM $C001 | 256 | $00..$FF (256 values) | 1 |
| `$C004` | ROM $C004 | 4 | $00,$01,$02,$03 | 2 |
| `$C012` | ROM $C012 | ? | ? | 1 |
| `$E800` | ROM $E800 | 8 | $00,$01,$02,$03,$04,$05,$06,$07 | 2 |
