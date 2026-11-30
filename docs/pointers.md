# Pointers and references (Stage 46)

Tool: `python -I tools/pointers.py` (report; writes `pointers.csv` locally), `--check` (14 invariants), `--doc` (the table in the appendix). Builds on `docs/variables.md` (the six zero-page pointers), `docs/data-classification.md` (streams and tables) and `docs/memory-map.md` (display lists, RAM areas). Static analysis of the reached code plus runs in the simulator (`tools/sim6502.py` now records every `(zp),Y` dereference). Addresses are program addresses (ADR-0004).

## 1. What carries an address (F-174 to F-180)
| Kind | Where | Resolved to |
|---|---|---|
| Control-flow references | 135 `JSR` and 76 `JMP`, all with direct targets; **no indirect jump, no return-address dispatch** | every target is the start of a decoded instruction: the control flow is fully static |
| Interrupt vectors | `VVBLKD` set once to `VBlankHandler` `$85D1`; `VKEYPD` once to `KeyboardHandler` `$85E5`; `VDSLST` set at four places to one of the three display-list handlers `$751C`, `$854F`, `$85A2` | constants (immediate pairs) |
| Display-list registers | `SDLSTL/H` and `DLISTL/H` always set together at five places to `DlRam` `$0480`, `DisplayListTitle` `$9F01`, `DisplayListBlank` `$865F` or `DisplayListGame` `$9EDF` | constants |
| Zero-page pointers | six: `$40`, `$42`, `InPtr` `$44`, `OutPtr` `$46`, `$4C`, `$5E` (section 2) | constants, table entries or computed with a constant page |
| Pointer tables in ROM | word tables `$9BA8` (5), `$9D03` (4), `$760E` (10); the split row table `$9290/$92A9` (25) | section 3 |
| ROM blocks copied to RAM | 26 loops `LDA rom,X / STA ram,X` | section 5 |
| Address arithmetic | 25 add/subtract-with-carry sites (carry chains) in 10 functions: `$7000` 6, `$9A06` 6, `$87D3` 3, `$917C` 3, `$97B4` 2, one each in `$8719`, `$8BEC`, `$8CB1`, `$935C`, `$96FC` | no 16-bit shifts; screen addresses come from the table of section 3, not from multiplication |
| Hardware base registers | `CHBASE` (character-set page), `PMBASE` (`$20`), colour and display registers | constants (Step 14, 15) |

## 2. The zero-page pointers (F-175)
| Pointer | Set up | Used for | Evidence |
|---|---|---|---|
| `InPtr` `$44` | three constants `$8003`, `$81E1`, `$9DF9` (the three compressed streams) in `$8391`; in `$917C` from the word table `$9BA8` (+ an offset), and constants `$0400`, `$0410` (reads of low RAM); in `$87D3` from the word table `$9D03`; in `$746D` from `$761A` (table `$760E`); in `$8CB1` computed `$9D39 - n` | reads: the decoders, sprite and shape data, texts | 17 `(zp),Y` reads; the stream constants are an exact match with the three streams (T-121) |
| `OutPtr` `$46` | three constants `$0800` (TitleMaster), `$3000` (RamFontB), `$1808` (RamFontA+8) in `$8391`; `$0F92` (`ScreenBuf+$392`) in `$8CB1`, walked up and down; computed in `$87D3`, `$917C`, `$96FC`, `$746D` with a high byte `$23`, `$24` or `$25` and a low byte from a variable | writes: decoder output, screen text, player/missile memory | the decoder outputs agree with F-084 |
| `$40`, `$42` | `$87D3` (`$8909`): low byte = `#$02 + $67`, high byte `$23` (`$40`) and `$41` + a returned count + 1 (`$42`) | stores into the player/missile pages | static; the page of `$42` is a Hypothesis |
| `$4C` | `$8B54`: high byte `#$FF + #$24` (page `$23` or `$24` depending on carry), low byte from a variable | stores into player/missile memory | static |
| `$5E` | `$9224` (`$9240`): both bytes from the split tables `$9290/$92A9` indexed by a row number | stores into `ScreenBuf` | the tables are the 25 row addresses (section 3, T-121) |
`$5E/$5F` also receive a start value: the 20-byte block `$9BB2` copied to `$5E-$71` by `$8DBB` begins with `$93 $0E`, i.e. the initial pointer is `$0E93` (`ScreenBuf+$293`; row 16, column 19 of the 40-column screen). Which maze position that is stays open (Hypothesis).
Stores through pointers reach only: the decoder outputs (`TitleMaster`, `RamFontA/B`), `ScreenBuf`, the player/missile pages and (`InPtr`) never RAM at all, because `InPtr` only reads (F-170).

## 3. Pointer tables (F-176, F-177)
- **Screen row table `$9290` (low bytes) and `$92A9` (high bytes), 25 entries:** entry *n* = `$0C00 + 40 x n`, the start of row *n* of the 40-byte-per-row screen buffer `ScreenBuf`. Verified for all 25 entries (T-121). The routine `$9224` looks a row up with Y and builds the pointer `$5E/$5F`: **this is the program's replacement for a multiplication by 40**.
- **Word table `$9BA8` (5 entries)** points to `$9B2C`, `$9B36`, `$9B4A`, `$9B5E`, `$9B75`: sprite shape blocks. The bytes there are bitmaps: `$38 $7C $FE $FE $FE $FE $FE $FE $7C $38` is a filled circle, the next blocks the same circle with a wedge cut out (a mouth opening facing different ways), and `$9B5E`/`$9B75` a figure with a wavy lower edge (`$00 $44 $C6 $C6 $EE $EE ...`). So the five entries are very probably the frames of the player and ghost sprites (Hypothesis, from the shapes; Stage 49/69 will decode them). `$917C` picks one by an index and adds an offset.
- **Word table `$9D03` (4 entries)** points to `$9C52`, `$9C5E`, `$9C6A`, `$9C76`: 12-byte records, spaced 12 bytes apart (F-103). **Word table `$760E` (10 entries)**: `$7622`, `$7648`, `$766E` (each twice) and `$7694`, `$7709`, `$777E`, `$7709`: the code (`$746D`) starts at entry 6 (`$761A`); all targets are inside the cartridge.
- Every entry of the three word tables points into the cartridge ROM (T-121).

## 4. Display lists and vectors (F-178)
All writes of the display-list pointer and shadow pointer are pairs of immediates and agree: four distinct lists (`DlRam`, blank, title, game). `VDSLST` is set to `$854F` when the title screen starts (`$73D0`, `$84E3`), to `$751C` by the screen set-up `$7200` (RAM display list) and to `$85A2` by the game screen set-up `$8665`: **each display list has its own handler** (F-106 already matched handler steps to interrupt lines). `VVBLKD` and `VKEYPD` are installed only once, by `$8391`.

## 5. ROM data copied into RAM (F-179)
26 copy loops move ROM tables into RAM (initial values): into zero page `$53-$56` (4 colour shadows), `$5E-$71` (20 bytes), `$6D`, `$8E`, `$A0`, `$A4`, `$A9` (3 bytes), `$08-$0F` (palettes, 4/8 bytes), `$0C-$0F` (4), `DlRam` (29), the player/missile pages (22 and 25 bytes of sprite data), the score-line text, the playfield texts (`GameScreen` lines at `$1C7A`, `$1C93`, `$1CF2`, `$1D04`, `$1D56`, `$1D6D`) and the glyphs `$18A8`. Full list: `python -I tools/pointers.py`.

## 6. Verification (T-121 to T-123)
- **Invariants** (`--check`, 14): no indirect jump; every `JSR/JMP` target is an instruction start; no return-address dispatch; the `InPtr` and `OutPtr` constants include the three stream inputs and outputs; the row tables hold `$0C00 + 40 x n` for 25 rows; every word-table entry points into the cartridge; `VVBLKD` and `VKEYPD` constants; every `VDSLST` constant is one of the three handlers; every display-list constant is a known list; the dynamic dereference test; three mutation tests.
- **Dynamic test (T-122):** the routines that set a pointer to constants or table entries and use it themselves were run with random inputs (30 trials each); all 75 dereferences fell inside the static target ranges (a constant allows 256 bytes below and 1 KB above for walking; a table entry 256 bytes above); none outside. Table overruns by out-of-domain indexes are counted separately (none occurred in the final run).
- **Mutation tests (T-123):** changing the `LDA #$E1` of the stream address, one entry of the row table, and the low byte of the keyboard vector are each detected (the last by the code tracer, which then meets an invalid instruction).
- **Corrected during the work (T-124):** table loads whose low and high bytes come from one interleaved table (Y incremented between the loads) were first not recognised; the nearest-name rule attributed ROM addresses beyond a data block to it (now limited by the block sizes); the dynamic test first used set-ups that were only steps.

## 7. Limits and open questions
1. Computed set-ups (12) are described but not resolved to ranges; they are bounded only by a constant high byte (player/missile pages) or are variable-dependent (`$9D39 - n`).
2. The meaning of `$67`, `$63` (low bytes of the player/missile pointers) is open (probably vertical positions of objects, Stage 47/48).
3. The sprite frame interpretation of `$9BA8` is a hypothesis from the bitmap shapes.
4. `$42`'s target page is derived, not resolved.

## Appendix: set-ups of every address pair (generated by `python -I tools/pointers.py --doc`)

| Pointer or register | Where (function) | Kind | Source | Resolved targets |
|---|---|---|---|---|
| $40 pointer | `$8909` (`$87D3`) | computed | low = #$02 adc $67; high = #$23 | - |
| $42 pointer | `$890B` (`$87D3`) | computed | low = #$02 adc $67; high = ? | - |
| $44 pointer InPtr | `$748A` (`$7470`) | copied | low = PmMissiles+$14; high = PmMissiles+$15 | - |
| $44 pointer InPtr | `$74D1` (`$746D`) | table | word table at $761A | `$7694` ROM $7694; `$7709` ROM $7709; `$777E` ROM $777E; `$7709` ROM $7709 |
| $44 pointer InPtr | `$74EC` (`$746D`) | half | only the lo byte is set (computed) | - |
| $44 pointer InPtr | `$74F0` (`$746D`) | step | INC of the hi byte | - |
| $44 pointer InPtr | `$8422` (`$8391`) | constant | $81E1 | `$81E1` PackedStream2 |
| $44 pointer InPtr | `$8468` (`$8391`) | constant | $8003 | `$8003` PackedStream1 |
| $44 pointer InPtr | `$847B` (`$8391`) | constant | $9DF9 | `$9DF9` PackedStream3 |
| $44 pointer InPtr | `$8702` (`$8702`) | step | INC of the lo byte | - |
| $44 pointer InPtr | `$8706` (`$8702`) | step | INC of the hi byte | - |
| $44 pointer InPtr | `$8937` (`$87D3`) | table | word table at $9D03 | `$9C52` ROM $9C52; `$9C5E` ROM $9C5E; `$9C6A` ROM $9C6A; `$9C76` ROM $9C76 |
| $44 pointer InPtr | `$8D0F` (`$8CB1`) | computed | low = #$39 sbc DecodeTemp; high = #$9D sbc #$00 | - |
| $44 pointer InPtr | `$91C3` (`$917C`) | table | word table at $9BA8 | `$9B2C` ROM $9B2C; `$9B36` ROM $9B36; `$9B4A` ROM $9B4A; `$9B5E` ROM $9B5E (+1) |
| $44 pointer InPtr | `$91CF` (`$917C`) | computed | low = ?; high = #$00 adc InPtr+1 | - |
| $44 pointer InPtr | `$91E3` (`$917C`) | constant | $0400 | `$0400` RAM $0400 |
| $44 pointer InPtr | `$9746` (`$96FC`) | computed | low = #$32 adc #$F0; high = #$00 adc #$9A | - |
| $44 pointer InPtr | `$975A` (`$96FC`) | constant | $0410 | `$0410` RAM $0410 |
| $46 pointer OutPtr | `$74AF` (`$746D`) | computed | low = PmMissiles+$13; high = #$25 | - |
| $46 pointer OutPtr | `$74F2` (`$746D`) | step | INC of the hi byte | - |
| $46 pointer OutPtr | `$841A` (`$8391`) | constant | $0800 | `$0800` TitleMaster |
| $46 pointer OutPtr | `$8470` (`$8391`) | constant | $3000 | `$3000` RamFontB |
| $46 pointer OutPtr | `$8483` (`$8391`) | constant | $1808 | `$1808` RamFontA+$8 |
| $46 pointer OutPtr | `$870B` (`$8709`) | step | INC of the lo byte | - |
| $46 pointer OutPtr | `$870F` (`$8709`) | step | INC of the hi byte | - |
| $46 pointer OutPtr | `$8907` (`$87D3`) | computed | low = #$02 adc $67; high = #$23 | - |
| $46 pointer OutPtr | `$891E` (`$87D3`) | computed | low = table $63 sbc #$02; high = ? | - |
| $46 pointer OutPtr | `$8CDE` (`$8CB1`) | constant | $0F92 | `$0F92` ScreenBuf+$392 |
| $46 pointer OutPtr | `$8CEB` (`$8CB1`) | step | INC of the lo byte | - |
| $46 pointer OutPtr | `$8CF7` (`$8CB1`) | step | DEC of the lo byte | - |
| $46 pointer OutPtr | `$8CF9` (`$8CB1`) | step | DEC of the lo byte | - |
| $46 pointer OutPtr | `$8CFB` (`$8CB1`) | step | DEC of the lo byte | - |
| $46 pointer OutPtr | `$8F0C` (`$87D3`) | computed | low = $67; high = #$23 | - |
| $46 pointer OutPtr | `$91EB` (`$917C`) | computed | low = $67; high = #$23 | - |
| $46 pointer OutPtr | `$921B` (`$9218`) | step | DEC of the lo byte | - |
| $46 pointer OutPtr | `$921F` (`$9218`) | step | DEC of the lo byte | - |
| $46 pointer OutPtr | `$9767` (`$96FC`) | computed | low = $63,indexed; high = #$24 | - |
| $46 pointer OutPtr | `$976D` (`$96FC`) | half | only the hi byte is set (?) | - |
| $4C pointer | `$8B54` (`$8B54`) | computed | low = ?; high = #$FF adc #$24 | - |
| $5E pointer | `$9240` (`$9224`) | table | split tables $9290 (low) / $92A9 (high) | `$0C00` ScreenBuf; `$0C28` ScreenBuf+$28; `$0C50` ScreenBuf+$50; `$0C78` ScreenBuf+$78 (+21) |
| SDLSTL/H (shadow display-list pointer) | `$7243` (`$7200`) | constant | $0480 | `$0480` DlRam |
| SDLSTL/H (shadow display-list pointer) | `$73C2` (`$7200`) | constant | $9F01 | `$9F01` DisplayListTitle |
| SDLSTL/H (shadow display-list pointer) | `$84D5` (`$8497`) | constant | $9F01 | `$9F01` DisplayListTitle |
| SDLSTL/H (shadow display-list pointer) | `$8652` (`$8650`) | constant | $865F | `$865F` DisplayListBlank |
| SDLSTL/H (shadow display-list pointer) | `$8674` (`$8665`) | constant | $9EDF | `$9EDF` DisplayListGame |
| DLISTL/H (display-list pointer) | `$7245` (`$7200`) | constant | $0480 | `$0480` DlRam |
| DLISTL/H (display-list pointer) | `$73C4` (`$7200`) | constant | $9F01 | `$9F01` DisplayListTitle |
| DLISTL/H (display-list pointer) | `$84D7` (`$8497`) | constant | $9F01 | `$9F01` DisplayListTitle |
| DLISTL/H (display-list pointer) | `$8654` (`$8650`) | constant | $865F | `$865F` DisplayListBlank |
| DLISTL/H (display-list pointer) | `$8676` (`$8665`) | constant | $9EDF | `$9EDF` DisplayListGame |
| VVBLKD (deferred vertical-blank vector) | `$839D` (`$8391`) | constant | $85D1 | `$85D1` code $85D1 (VBlankHandler) |
| VDSLST (display-list interrupt vector) | `$7239` (`$7200`) | constant | $751C | `$751C` code $751C (DliPlayfieldColours) |
| VDSLST (display-list interrupt vector) | `$73D0` (`$7200`) | constant | $854F | `$854F` code $854F (DliHandler_854F) |
| VDSLST (display-list interrupt vector) | `$84E3` (`$8497`) | constant | $854F | `$854F` code $854F (DliHandler_854F) |
| VDSLST (display-list interrupt vector) | `$8682` (`$8665`) | constant | $85A2 | `$85A2` code $85A2 (DliFontSwitch) |
| VKEYPD (keyboard vector) | `$83A7` (`$8391`) | constant | $85E5 | `$85E5` code $85E5 (KeyboardHandler) |

**Correction (Step 33):** the display lists `$9EDF` and `$9F01` were named the other way round in this document and in Step 17: `$9EDF` is the title/menu list (now `DisplayListTitle`) and `$9F01` the maze list (`DisplayListMaze`) (F-261).
