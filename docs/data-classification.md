# Initial data region identification (Stage 24)

Tools: `python -I tools/data_usage.py` (how reached code uses each referenced ROM address), `python -I tools/decode_streams.py` (extent and size of the compressed streams), and the region database (`python -I tools/build_regions.py`, local `analysis/db/`). Everything is derived from reached code (3,369 instructions) plus two code routines read in detail. Raw outputs: `analysis/step16/` (local).
Status labels as in `docs/conventions.md`.

## 1. Main finding: the start-up code decompresses data (F-084)
The unclassified 902-byte block before the entry point turned out to be **compressed data**. The game's start-up code (`$8386`) unpacks three streams into RAM with two small decompressors, both read directly from the program:

| Stream | ROM | Bytes (incl. end marker) | Decoder | Output | What the output looks like |
|---|---|---|---|---|---|
| 1 | `$8003-$81E0` (file `0x2003-0x21E0`) | 478 | B (routine `$86CC`) | 808 bytes at RAM `$3000-$3327` | 101 glyphs of 8 bytes: a RAM character set (CHBASE `$30` is in the table at `0x3DBE`; Hypothesis, strong) |
| 2 | `$81E1-$8385` (`0x21E1-0x2385`) | 421 | A (routine `$842A`) | 920 bytes at RAM `$0800-$0B97` = 23 lines x 40 columns | the master copy of the title/menu playfield screen: the title display list has exactly 23 mode-4 lines of 40 bytes, and `$0800 -> $0C00` is copied (F-073). Hypothesis (strong) |
| 3 | `$9DF9-$9E5A` (`0x3DF9-0x3E5A`) | 98 | B | 160 bytes at RAM `$1808-$18A7` = 20 glyphs | the first custom glyphs of the RAM font at `$1800`; 32 more raw bytes (4 glyphs) are copied unpacked from ROM `$9E5B` to `$18A8` |
Stream 1 ends exactly where stream 2 begins, and stream 3 sits inside what I had called the message block. Three bytes at `0x2000-0x2002` (`4A 4A 48`) precede stream 1 and are not used by the decoders (unknown).

**Decoder A** (zero-page pointers `$44/$45` input, `$46/$47` output): a byte below `$80` is a literal; `$80-$BF` means "`(b & $3F) + 1` copies of the next byte"; `$C0-$FE` means "output `b & $3F`, then the high nibble and the low nibble of the next byte"; `$FF` ends the stream.
**Decoder B** (dictionary): a byte below `$40` outputs dictionary entry `b`; a byte `$40-$FE` outputs entry `b & $3F` exactly `(b >> 6) + 1` times; `$FF` ends the stream.
**Dictionary:** 63 entries at `$9D75-$9DB3` (file `0x3D75-0x3DB3`); every entry is used by streams 1 and 3. The values are 2-bit-pixel patterns (`$00 $01 $02 $03 $04 $05 $08 ... $55 ... $AA`-like), i.e. the output is bitmap data.
The decoder helper routines `$8700`, `$8702`, `$8709`, `$8712` are among the most-called subroutines (read next byte, advance input, store output, read high nibble).
Both decoders reproduce all three streams to their terminator with sane sizes (T-054); the decoded content is not stored in the project (derived material); full decoding of the resources belongs to Stages 69-70.

## 2. Data classes found (by how the code uses them; F-085)
52 groups of referenced ROM data (79 distinct base addresses):
| Class | Groups | Examples (file offset) |
|---|---|---|
| Character-set / screen text copied to RAM | 12 | message block `0x3DB4-0x3F58`, `0x3D40`, `0x3D68` |
| Parameter tables read into zero page | 11 | 7 columns x 4 rows at `0x3AD4-0x3AEC` (7 values per game-state entry loaded into `$57-$5D`) |
| POKEY sound data | 5 | 59 four-byte records at `0x1EE0-0x1FCB` (see 3); two 64-entry frequency tables `0x3C83` and `0x3CC3`; `0x2BE1`; `0x3D12` |
| Compare tables | 5 | 7 columns at `0x38B1-0x38C9`, `0x3954`, `0x3963`, `0x3BC6`, `0x3BD0` |
| Blocks copied through a zero-page pointer (16-byte units) | 5 | `0x3B88`, `0x3C3A`, `0x3C46`, `0x3D21`, `0x3EB7` (probably sprite/shape images) |
| Pointer tables (lo/hi pairs) | 3 | `0x3BA8`, `0x3D03`, `0x3EC5` |
| Sprite shape data to player/missile RAM `$2300` | 2 | index table `0x156B` and data `0x1571`, `0x15F5` |
| Colour tables | 2 | 6 rows x 4 colours at `0x1922-0x1934` (read by the display-list interrupt handler at `$551C` into the four playfield colour registers); 9-byte palette at `0x3C11` and `0x3C19` into the colour shadows |
| Display-list template | 1 | `0x154E` (29 bytes) |
| Arithmetic table | 1 | `0x39FD` |
| Not classified by the heuristic ("other") | 5 | `0x160E`, `0x3416`, `0x3D75` (dictionary), `0x3DBE`, `0x3EA4` |

## 3. Specific data blocks
- **ROM character set:** file `0x1C00-0x1EDF` (736 bytes = 92 glyphs; CHBASE `$7C` at `$5521`, inside the display-list interrupt handler `$551C`). The 1 KB font area is shared: from `0x1EE0` the same pages hold sound data, so the font is shorter than 1 KB (F-083).
- **Sound records:** file `0x1EE0-0x1FCB`, 236 bytes = 59 records of 4 bytes (`AUDF1, AUDC1, AUDF2, AUDC2`: e.g. `48 AA 90 A8`), written to POKEY registers `$E800-$E803` by the code at `$53EF-$5401` (a music or sound-effect sequence). 236 is divisible by 4, which supports the record structure. The remaining bytes up to `0x1FFF` are zero.
- **CHBASE table:** `0x3DBE-0x3DC2` = `18 F8 30 F8 30`: the character-set bases `$1800`, `$F800` (firmware font), `$3000`, `$F800`, `$3000` selected one after another by the display-list interrupt handler `$85A2` (index in `$20`), so different bands of the screen use different fonts (the RAM font at `$1800`, the firmware font and the `$3000` font).
- **Message block** (now `0x3DB4-0x3DF8`, `0x3E5B-0x3EDE`, `0x3F24-0x3F58`, 254 bytes): screen-code text, the CHBASE table above, offsets used with the credit and other parameter bytes.

> **Update (Step 18):** exact table extents from loop bounds and pointer tables reduced the unclassified data further (to 1,234 bytes in 18 regions); the current state is in `docs/code-data-separation.md` section 3.

## 4. Region database after this step (46 regions; F-086)
| Class | Bytes | Regions | Change from Step 15 |
|---|---|---|---|
| code | 6,927 | 12 | |
| unused FF | 4,096 | 1 | |
| data_unclassified | 1,891 | 13 | was 2,853 |
| compressed_data | 997 | 3 | new |
| charset | 736 | 1 | was 1,024 (font ends where the sound data starts) |
| fill_zero | 1,021 | 5 | |
| text | 254 | 3 | was 352 |
| sound_data | 236 | 1 | new |
| display_list | 104 | 4 | |
| dictionary | 63 | 1 | new |
| fill_ff | 35 | 1 | |
| header | 24 | 1 | |
Remaining unclassified regions (1,891 bytes): `0x156B-0x16E9` (383), `0x1701-0x17A6` (166, no references), `0x17CA-0x1939` (368; colour table inside), `0x2000-0x2002` (3), `0x2BE1-0x2BEB` (11), `0x3290-0x32C1` (50), `0x3416-0x34AF` (154), `0x37AD-0x37B3`, `0x3852-0x385A`, `0x38B1-0x38CC`, `0x3954-0x3971`, `0x39FD-0x3A05` (small tables inside the code), and `0x3AD4-0x3D74` (673 bytes, 30 references: parameter, compare, pointer, sound and shape tables).

## 5. Open questions
1. Exact extents of the many small tables (they need the loop bounds; Stage 29 and 49).
2. What the 166-byte block `0x1701-0x17A6` is (no references from reached code) and the 3 bytes `4A 4A 48`.
3. Whether the `$3000` data really is a character set (CHBASE `$30` suggests so; check with Altirra, Stage 55).
4. The use of the pointer tables' targets (copy sources of 16-byte blocks).
