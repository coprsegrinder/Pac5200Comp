# Resources: texts, fonts, graphics and sounds (Stages 69-70)

Tool: `tools/resources.py` (`--check` 13 properties, `--mutations` 6, `--doc` the tables below, `--render` local pictures in `analysis/step36/`). Findings F-292 to F-302, tests T-222 to T-231. Builds on `docs/data-classification.md` (the compressed streams), `docs/lookup-tables.md` (the blocks) and `docs/input-output-reconstruction.md` (display lists, sprite memory). **No derived resource is stored in the repository** (ADR-0001): the tool rebuilds every resource from the user's ROM, and the pictures it can draw stay in the ignored `analysis/` folder. This page describes formats and where each resource is used, and quotes only the short screen labels needed to name a string.

## 1. Where the resources come from
| Resource | ROM | In RAM / used as | Size | Evidence |
|---|---|---|---|---|
| Maze master (stream 2, decoder A) | `$81E1-$8385` | `$0800`, 23 rows x 40 glyph codes; copied to the working screen `$0C00` at round start | 920 | F-292, F-294 |
| Font B (stream 1, decoder B) | `$8003-$81E0` | `$3000`, 101 glyphs of 8 bytes, 2 bits per pixel (4 pixels wide) | 808 | F-292, F-293 |
| Font A (stream 3, decoder B, plus 32 raw bytes at `$9E5B`) | `$9DF9-$9E5A`, `$9E5B-$9E7A` | `$1808-$18C7`, 24 glyphs (the logo pieces of the 20-column lines) | 192 | F-292, F-293 |
| Firmware font | not on the cartridge | `$F800`, used for the score lines and the other text | - | F-293 |
| Cartridge font `$7C00` | `$7C00-$7EDF` (92 glyphs, 736 bytes) | **never selected** in the runs | 736 | F-293 |
| Text strings | nine blocks `$9DB4-$9F58` (Section 3) | copied to the screen buffers by the title and game routines | 9 to 20 each | F-296 |
| Player frames | `$9B2C-$9B87` (five blocks) | cut to 10 rows in the missile memory `$2300` | 92 | F-297 |
| Ghost bodies | `$9AF0-$9B2B` (six 10-row shapes) | composed with a skirt row into the player memory `$2400-$27FF` | 60 | F-298 |
| Intermission music | `$7EE0-$7FCB`: 59 records of 4 bytes | POKEY channels 1 and 2 | 236 | F-299 |
| Start jingle | `$9C83-$9CC2`, `$9CC3-$9D02` | AUDF1 and AUDF2 | 128 | F-300 |

## 2. Fonts and graphics (Stage 70)
- **Formats.** All three cartridge-made sets are character sets for ANTIC modes 4 and 6/7: 8 bytes per glyph, 2 bits per pixel (modes 4) or 1 bit per pixel (modes 2, 6, 7), plane order from the high bit. The decoders of Step 16 reproduce the streams exactly: the decoded bytes equal the RAM at `$3000`, `$1808`, `$18A8` and `$0800` in all 34 recorded images taken after start-up (F-292).
- **Which set is used where (raster run).** The display-list handlers write CHBASE `$F8` (firmware), `$18` (font A) and `$30` (font B) at fixed scan lines; the title screen switches at five display-list interrupts per frame, the maze screen once (`$30` from line 39). The cartridge's own set at `$7C00` is never selected; no write of `$7C` to CHBASE was observed. In the single frame 701 (the start of a game) four values come from ROM bytes `$9DC3-$9DC7`, the bytes that follow the five-entry base table: the handler reads one entry too far for that frame (F-293).
- **Font B** (`$3000`, 101 glyphs; drawn with `--render`): maze pieces (glyphs 3 to 33 and 97 to 100), the dot (1) and the power pellet (2), the READY! and game-over letters, the fruit symbols and their score digits. The glyph 155 (`$9B` with bit 7) is the life icon; glyphs 58 upwards in pairs are the level symbols (F-294).
- **The maze master** is **the maze**, not the title screen (correction of the Step 16 reading: F-295): 23 rows of 40 glyph codes with 37 distinct glyphs; 194 empty cells, **256 dots** and **4 power pellets** (= the 260 of the board-clear rule, F-277). The pellets lie at rows 3 and 16, columns 3 and 36, which are the pellet positions of the eating rule with Y = `$24` + 8 x row and X = `$2E` + 4 x column. The glyph census is in Appendix A.
- **Working copy.** `$0C00` equals the master in every recorded game image except the eaten dots and pellets (cleared to 0), the middle row (the READY! message) and the bottom row (lives and level symbols). The dots cleared plus the pellets cleared in `PelletMask` equal `DotsEaten` in all 17 images after set-up; the bottom row holds one life icon per `PlayerLives` (columns 4, 6, 8) and one two-glyph level symbol per level from column 26 on (F-294).
- **Sprites.** The player is one 10-row image in the missile memory chosen from five ROM blocks of 10, 20, 20, 23 and 19 bytes (a closed frame, then two to three frames per direction); the observed images are rows cut from these blocks. Each ghost is a 10-row **body** from `$9AF0-$9B2B` (five bodies with eyes in different positions plus an eyes-only image) with an eleventh **skirt row** of `$54` or `$AA` that alternates as the animation; all 29 distinct ghost images in the recorded states are one body plus one skirt (F-297, F-298). The earlier reading of `$9AEC-$9B2B` as "values copied to `$5D`" was wrong: it is the first four bytes `02 03 03 03` (not a shape) and the ghost shapes (F-301).
- **Rendering check.** `--render` draws the maze master, the font sheet and the title and game screens from the recorded RAM, the decoded fonts, the display lists and the CHBASE switches. The pictures read as the game's screens (checked by eye: the title logo, the menu texts, the maze with dots, pellets, tunnel and ghost house, the READY! message, the lives and the level symbol) (M test T-231).

## 3. Texts (Stage 69)
| Address | Bytes | Screen text (decoded) | Seen on a screen |
|---|---|---|---|
| `$9DB4` | 10 | HIGH SCORE | yes |
| `$9DC3` | 20 | TO CHANGE DIFFICULTY | yes |
| `$9DD7` | 16 | PRESS START TO   | yes |
| `$9E7B` | 16 |    BY JAMES      | no |
| `$9E8B` | 16 | ANDREASEN        | no |
| `$9F24` | 11 | PLAYER GAME | yes |
| `$9F2F` | 16 | PRESS ??? PLAYER | yes |
| `$9F3F` | 16 | PRESS GAME LEVEL | yes |
| `$9F4F` | 9 | PLAY GAME | yes |

- **Encoding.** The 5200 internal screen code: `$00` space, `$10-$19` digits, `$21-$3A` letters; bit 7 is inverse video. The codes `$D1`, `$CD`, `$D2` and similar in the menu lines are inverse symbols that the decoder shows as `?` (the glyphs are in the firmware font; not decoded further) (F-296).
- **Where they are used.** The strings are copied to the 20-column screens at `$1C00` and the 40-column lines at `$2000`; seven of the nine were found byte for byte in the screen RAM of the recorded images. The two credit lines (`$9E7B`, `$9E8B`, inverse video) were never on a screen in the runs: Not verified.
- **Corrections.** The 14 bytes `$9DEB-$9DF8` (`3A 3C 3E 3E 40 ...`) are an increasing table, not text; the block `$9DB4` start is the high-score label (F-296, F-301).

## 4. Sounds (Stage 70)
- **Intermission music.** The 59 records at `$7EE0` (four bytes: AUDF1, AUDC1, AUDF2, AUDC2) are followed by zero bytes, so an act is 60 steps with a silent last step. The sequencer `$73E3` writes one record every fifth frame. In the recorded intermission the 120 observed steps (two acts) equal the table in order, 5 frames apart, with 1 frame at the act change (F-299). 26 distinct records occur among the 59. The AUDC values are `$A0-$AA` (pure tone, volume 0 to 10; read from the bytes, not played back).
- **Start jingle.** `GameStep` writes `FrequencyTableA[x]` to AUDF1 and `FrequencyTableB[x]` to AUDF2 for x = 0 to 63, one pair every fourth frame (256 frames), with channel 1 at `$A8` and channel 2 at `$A4`; the observed writes of five runs equal the two tables exactly (F-300).
- **Other sounds** (dot eating, pellet, ghost eaten, death) are computed by their routines from register arithmetic (`$8C21`, `$8EA3-$8EE6`, `$9034-$909B`) and have no tables; they were documented in Steps 22 and 34. `AUDCTL` `$E808` is written at four sites but never seen written in the runs.
- **Not verified:** how the tones sound (no audio capture); the note names of the records; the fruit and extra-life sounds (not reached in the runs).

## 5. Limits
- The pictures of this step were checked by eye; later the port's video model was compared with Altirra's pictures cell by cell (`video-subsystem.md`, `testing-and-equivalence.md`). The text identification of letters comes from the render and the screen-code table.
- Two strings and the fruit graphics were never displayed in the runs; the ROM set at `$7C00` and some font B glyphs (34 to 96) were seen only on the glyph sheet.
- Ghost bodies: five of the six shapes were seen in the recorded states; the sixth (the eyes-only image, presumably for an eaten ghost) was not.

## 6. Resources of the port
The port takes the original's graphics, texts, tables and music from the user's ROM while it runs; none are in the repository. What it adds or measures:

| Resource | Where | Origin |
|---|---|---|
| Score-line font and firmware code | built from `5200.rom` into the program | the user's file (ADR-0010, ADR-0011) |
| Colour table | `src/port/hw/src/palette.cpp` | measured from Altirra (`tools/gen_palette.py`) |
| Screen-fetch cycle patterns | `src/port/hw/src/dma_patterns.inc` | measured from Altirra (`tools/gen_dma_patterns.py`) |
| Menu font (5x7), pad and key icons | `src/port/app/canvas.hpp`, `controls.hpp` | the project's own, drawn by the program |
| Achievement chime | `src/port/app/sound.hpp` | the project's own, computed (four notes) |
| CRT shaders and their lookup textures | `third-party/crt-shaders/` | libretro's, GPL-2.0, unchanged |
| PNG test files | `tests/png_vectors.hpp` | made up (`tools/gen_png_vectors.py`) |

The fruit graphics and the fruit and extra-life sounds, not reached when this page was written, are reached by the comparison run of Step 78.

## Appendix A. Maze master glyph census and strings (`tools/resources.py --doc`)
| Glyph | Cells in the master | Role (from the position and the runs) |
|---|---|---|
| 0 | 194 | empty |
| 1 | 256 | dot |
| 2 | 4 | power pellet |
| 3 | 14 | maze wall or ghost-house piece |
| 4 | 14 | maze wall or ghost-house piece |
| 5 | 17 | maze wall or ghost-house piece |
| 6 | 17 | maze wall or ghost-house piece |
| 7 | 3 | maze wall or ghost-house piece |
| 8 | 12 | maze wall or ghost-house piece |
| 9 | 3 | maze wall or ghost-house piece |
| 10 | 12 | maze wall or ghost-house piece |
| 11 | 2 | maze wall or ghost-house piece |
| 12 | 178 | maze wall or ghost-house piece |
| 13 | 31 | maze wall or ghost-house piece |
| 14 | 32 | maze wall or ghost-house piece |
| 15 | 31 | maze wall or ghost-house piece |
| 16 | 34 | maze wall or ghost-house piece |
| 17 | 2 | maze wall or ghost-house piece |
| 18 | 2 | maze wall or ghost-house piece |
| 19 | 15 | maze wall or ghost-house piece |
| 20 | 15 | maze wall or ghost-house piece |
| 21 | 2 | maze wall or ghost-house piece |
| 22 | 2 | maze wall or ghost-house piece |
| 23 | 2 | maze wall or ghost-house piece |
| 24 | 2 | maze wall or ghost-house piece |
| 25 | 2 | maze wall or ghost-house piece |
| 26 | 2 | maze wall or ghost-house piece |
| 28 | 2 | maze wall or ghost-house piece |
| 29 | 2 | maze wall or ghost-house piece |
| 30 | 2 | maze wall or ghost-house piece |
| 31 | 2 | maze wall or ghost-house piece |
| 32 | 2 | maze wall or ghost-house piece |
| 33 | 2 | maze wall or ghost-house piece |
| 97 | 2 | maze wall or ghost-house piece |
| 98 | 2 | maze wall or ghost-house piece |
| 99 | 2 | maze wall or ghost-house piece |
| 100 | 2 | maze wall or ghost-house piece |

| Address | Bytes | Screen text (decoded) | Seen on a screen |
|---|---|---|---|
| `$9DB4` | 10 | HIGH SCORE | yes |
| `$9DC3` | 20 | TO CHANGE DIFFICULTY | yes |
| `$9DD7` | 16 | PRESS START TO   | yes |
| `$9E7B` | 16 |    BY JAMES      | no |
| `$9E8B` | 16 | ANDREASEN        | no |
| `$9F24` | 11 | PLAYER GAME | yes |
| `$9F2F` | 16 | PRESS ??? PLAYER | yes |
| `$9F3F` | 16 | PRESS GAME LEVEL | yes |
| `$9F4F` | 9 | PLAY GAME | yes |
