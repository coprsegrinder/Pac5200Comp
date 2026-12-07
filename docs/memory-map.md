# Memory layout (Stage 20)

> **As of Stage 20, from static analysis only.** Later corrections: `$0800` holds the maze (F-295); the sprite memory layout is confirmed. The current picture: `original-software.md`.

Source: `python -I tools/memory_map.py` (reached code only: 3,369 instructions, 57.4% of the non-erased ROM bytes; everything below is therefore a **lower bound** on what the program uses). Roles are labelled *Confirmed* (read directly from code constants/copy loops), or *Hypothesis*. Raw tool output is kept locally in `analysis/step14/`.
This is the structure of the data, not the data itself.

## 1. CPU address space (summary)
| Range | Content |
|---|---|
| `$0000-$3FFF` | 16 KB RAM (details in section 2) |
| `$4000-$5FFF` (+ mirror `$6000-$7FFF`) | cartridge chip A, file `0x0000-0x1FFF` |
| `$8000-$9FFF` (+ mirror `$A000-$BFFF`) | cartridge chip B, file `0x2000-0x3FFF` |
| `$C000-$C0FF` / `$D400-$D4FF` / `$E800-$E8FF` | GTIA / ANTIC / POKEY |
| `$F800-$FFFF` | console firmware (2 KB; its first 1 KB is the console's font) |
The game uses ROM addresses from both mirrors (e.g. a character set at `$7C00` is file `0x1C00`, the same bytes as `$5C00`).

## 2. RAM map
Evidence per row: reached-code accesses, set-up constants, copy loops (F-070 to F-075).
| RAM range | Role | Status |
|---|---|---|
| `$0000-$00FF` | Zero page. 164 distinct addresses used (`$00-$F3`). `$00-$10` are the console's variables (`POKMSK`, frame counter `$01/$02`, `CRITIC` `$03`, attract `$04`, shadow display-list pointer `$05/$06`, `SDMCTL` `$07`, colour shadows `$08-$10`); `$11-$18` are written by the firmware each frame from the controller pots (F-063, F-067); the rest are game variables | Confirmed (usage); names pending |
| `$0100-$01FF` | Stack (firmware sets the stack pointer to `$FF`) | Confirmed |
| `$0200-$021F` | Console RAM vectors; the game writes `$0204`, `$0206`, `$020A` (F-062) | Confirmed |
| `$0400-$04FF` | RAM display list at `$0480` (29 bytes copied from ROM `$754E`), plus variables up to `$04C1` (e.g. `$04C0`, written from an index in the routine at `$5200`) | Confirmed |
| `$0800-$0BFF` | 1 KB source buffer, read page-by-page and copied to `$0C00-$0FFF` (copy loops at `$9124-$9136`) | Confirmed (copy); contents: 920 bytes (23 lines x 40) unpacked from ROM stream `$81E1` by decoder A at start-up (F-084): the title/menu screen (Hypothesis, strong) |
| `$0C00-$0FFF` | 1 KB working buffer; the title/menu display list uses it as 40-byte-per-line screen memory for 23 mode-4 lines starting `$0C00`; the game screen list uses `$0F70` for two bottom mode-4 lines | Confirmed (display lists) |
| `$1000-$13FF`, `$1400-$17FF` | Two 1 KB backup buffers: `$0C00-$0FFF` is saved to both (loops at `$9142-$9172`) and restored from either (loops at `$8A47-$8A83`) | Confirmed (copies); purpose Hypothesis "save/restore of the playfield (e.g. for restart after losing a life)" |
| `$1800-$1BFF` | **RAM character set** (CHBASE `$18` at `$85AF` and in the CHBASE table). Glyphs 1-20 (`$1808-$18A7`, 160 bytes) are unpacked from ROM stream `$9DF9` by decoder B, 4 more glyphs (`$18A8-$18C7`) are copied raw from ROM `$9E5B` (F-084) | Confirmed (loading); use as font Hypothesis (strong) |
| `$1C00-$1D7B` | Screen memory (mode 6/7, 20 bytes per line) for the game-screen display list (`LMS $1C00`, 19 lines); message text from ROM is copied to offsets inside it (`$1C7A`, `$1C93`, `$1CF2`, `$1D04`, `$1D56`, `$1D6D`) | Confirmed |
| `$2000-$2027` (+ `$200F...`) | Screen memory for the top score line (mode 2, 40 bytes); "HIGH SCORE" text is copied from ROM `$9DB4` to `$200F` (loop at `$83FF`); `$2039-$203E` is cleared at start-up | Confirmed (LMS and copy); `$2039-$203E` purpose unknown |
| `$2300-$27FF` | Player/missile memory (hypothesis from `PMBASE=$20`, `SDMCTL=$3E` = single-line resolution: missiles `$2300`, players `$2400`, `$2500`, `$2600`, `$2700`). Writes found to all five pages | Hypothesis (strong; based on the standard ANTIC layout, not yet checked in the emulator) |
| `$2400-$24F0` | The RAM display list at `$0480` also points three mode-4 lines at `$2400`, `$2450`, `$24A0`: this overlaps the player-0 page, so that screen (routine at `$5200`) presumably runs with sprites off | Hypothesis |
| `$3000-$33FF` | 808 bytes (`$3000-$3327`) unpacked from ROM stream `$8003` by decoder B; probably a 101-glyph RAM character set (CHBASE `$30` is in the table at `0x3DBE`); only written by reached code (ANTIC reads it through CHBASE) | Confirmed (loading); use as font Hypothesis (strong) |
| `$0300-$03FF`, `$0500-$07FF`, `$1E00-$1FFF`(mostly), `$2800-$2FFF`, `$3400-$3FFF` | Not referenced by reached code (the firmware uses `$3C80-$3CA1` for its banner, before the game starts) | Free as far as known |

## 3. Display lists (F-071)
| Display list | Where | Content |
|---|---|---|
| Blank | ROM `$865F` (6 bytes) | 3 x 8 blank lines then jump to itself: used to turn the picture off (set at `$8650`) |
| Title/menu | ROM `$9F01` (35 bytes; selected at `$53C2` and `$84D5`) | 3 blank groups; 2 mode-2 text lines (screen `$2000`); 23 mode-4 lines (screen `$0C00`); 4 lines with display-list interrupts |
| Game screen | ROM `$9EDF` (34 bytes; selected at `$8674`) | 2 blank groups; 2 mode-2 lines (`$2000`); 17 mode-6 and 2 mode-7 lines (screen `$1C00`); 2 mode-4 lines (screen `$0F70`); 5 lines with display-list interrupts |
| RAM list | RAM `$0480`, template ROM `$754E` (29 bytes; copied at `$522E`, selected at `$5243`) | 13 blank groups; 2 mode-2 lines (`$2000`); 3 mode-4 lines with horizontal scroll (`$2400`, `$2450`, `$24A0`); 1 display-list interrupt |
Mode names follow cc65's `_antic.h`. The screen contents are character codes: pictures are made with custom character sets, which is why `CHBASE` is changed so often.

## 4. Character sets (F-070)
| CHBASE | Address | Where | Use |
|---|---|---|---|
| `$7C` | `$7C00` (= `$5C00`, file `0x1C00-0x1FFF`) | cartridge ROM, 1 KB | set at `$5521`, inside the display-list-interrupt handler at `$551C` (the handler stored in `VDSLST` as `$751C`) |
| `$F8` | `$F800` | console firmware ROM | built-in font, selected at `$8519` and `$85D9` |
| `$18` and values read from a table | `$1800`, others | RAM (`$1800-$1BFF` loaded from ROM) and table-driven | selected at `$85B4`, `$85C6`, `$855F` |
Dependence on the firmware font (`CHBASE=$F8`) is a requirement for the port: the font bytes are firmware data and must be recreated or captured legitimately (not redistributed).

## 5. ROM map (file offsets; F-072 to F-075)
| File range | CPU (canonical) | Class |
|---|---|---|
| `0x0000-0x0FFF` | `$4000-$4FFF` | unused (`FF`) |
| `0x1000-0x11A2`, `0x1200-0x154D` | `$5000-$51A2`, `$5200-$554D` | reached code (2 spans, 1,265 bytes) |
| `0x154E-0x156A` | `$554E-$556A` | display-list template for RAM `$0480` (29 bytes) |
| `0x154E-0x16A2` and 6 more small regions up to `0x1939` | `$554E-$5939` | unclassified data (about 1,400 bytes incl. the template): not code as far as traced; contains pointer/parameter bytes and graphics-like patterns |
| `0x193A-0x1C0E` | `$593A-$5C0E` | zero fill (725 bytes) |
| `0x1C00-0x1EDF` | `$5C00-$5EDF` | ROM character set (CHBASE `$7C`), 736 bytes = 92 glyphs (the first characters are blank) |
| `0x1EE0-0x1FCB` | `$5EE0-$5FCB` | POKEY sound data: 59 records of 4 bytes (F-083); `0x1FCC-0x1FFF` is zero fill |
| `0x2000-0x2002`, `0x2003-0x21E0`, `0x21E1-0x2385` | `$8000-$8385` | 3 unknown bytes, then two compressed data streams (478 and 421 bytes) unpacked at start-up (F-084; `docs/data-classification.md`) |
| `0x2386-0x3A05` etc. | `$8386-$9AD3` | reached code (10 spans, about 5,660 bytes) |
| `0x3AD4-0x3D74` | `$9AD4-$9D74` | unclassified tables (673 bytes, 30 referenced read addresses): parameter, compare, pointer, sound and shape tables |
| `0x3D75-0x3DB3` | `$9D75-$9DB3` | 63-entry dictionary for decoder B (F-084) |
| `0x3DB4-0x3F58` | `$9DB4-$9F58` | message block (screen codes and parameters; contains the credit and the CHBASE table at `0x3DBE`); inside it the compressed stream 3 at `0x3DF9-0x3E5A` and the display lists at `0x3EDF` (`$9EDF`) and `0x3F01` (`$9F01`) |
| `0x3F58-0x3FE7` | `$9F58-$9FE7` | zero fill |
| `0x3FE8-0x3FFF` | `$9FE8-$9FFF` | cartridge header |
Totals (`memory_map.py`): reached code 42.3%, unused FF 25.0%, unclassified 18.5%, zero fill 10.4%, message block 2.1%, FF fill 1.1%, display lists 0.5%, header 0.1%. The unclassified 3,037 bytes (25 regions) are data tables and graphics (shapes, maze/level data, sound data are expected) or code that is only reached through handlers or computed addresses my tracer does not follow yet. They are classified in Stages 29 and 49.

## 6. Block copy loops (F-073)
The program moves data in 256-byte pages with `LDA abs,X / STA abs,X`: playfield `$0800 -> $0C00`, save `$0C00 -> $1000` and `$1400`, restore back to `$0C00`, ROM text and font data into the screens and the RAM font. This is the evidence behind the buffer roles in section 2.

## 7. Open questions
1. Roles of `$2039-$203E` and of most zero-page variables (naming starts in Stage 41). (`$0800` and `$3000` are explained in `docs/data-classification.md`.)
2. Contents of the remaining unclassified ROM regions: 13 regions, 1,891 bytes (Stages 29, 49).
3. Dynamic confirmation of the sprite memory layout and the buffers (Stage 55; use Altirra memory dumps while playing).
4. Whether any code/data in the unclassified area is addressed through the second mirror in ways my tool does not see.
