# Input and output processing (Stages 63-64)

Tools: `tools/inputproc.py` (the three input paths as models, each checked against the ROM routine in the simulator and against the live game: `--check` 6 properties, `--mutations` 3), `tools/outputproc.py` (display lists, raster timeline, sprite memory: `--check` 6 properties, `--mutations` 2, `--doc`, `--raster`), `tools/replay.py` (one main-loop pass and the vertical-blank and display-list handlers replayed in the simulator: `--check` 3 properties, `--mutations` 2), `tools/antic.py` (display list decoder), `tools/dynamic.py` (new scenarios `replay`, `replay2`, `raster`). Run results are derived material and stay local (ADR-0001). Addresses are program addresses; names are inferred (ADR-0005).

## 1. Input processing (Stage 63)

### 1.1 The data flow
```
controller pots --(firmware, once per frame)--> PADDL0..7 ($11-$18)
   --(GameStep, every pass while the player is active: $8A18)-->  function $7000
        flags: $EC/$ED (X axis high/low), $EB/$EA (Y axis high/low), $EF (side bits $C0/$30)
        request: $8A (0, 1 up, 2 down, 4 left, 8 right) and the previous request $EE
   --> rules loop $7153: junction mask from JunctionDirections -> player direction ActorDir[4] ($71)
   --> step: speed accumulator ($99D6), move one pixel ($98E3), dots and score ($9224)
keys    --(firmware keyboard IRQ, translated key in A)--> key handler $85E5 (debounce, menu, pause, start, reset)
collisions, random number --(hardware reads in GameStep and UpdateGhostTargets)
```
Each player uses his own controller: `$7000` indexes the pot pair with `X = 2 x CurrentPlayer` (`$11/$12` for player 1, `$13/$14` for player 2). The fire buttons (`TRIG0-3`), the console keys (`CONSOL`) and the pot registers are **never read** by the cartridge: the only hardware reads are four (section 1.5).

### 1.2 The stick (function `$7000`, first part; F-266)
- A pot value below `$40` is a *low* deflection (left or up), a value of `$A0` or more a *high* one (right or down); the centre is `$72` and the band `$40-$9F` is a dead zone. One deflection gives its direction.
- With two deflections (a diagonal) the **stronger axis** wins. The strength of a side is the pot value itself on the low side and `$C8 - value` (8-bit) on the high side; the smaller number is stronger. If the two strengths differ by **5 or less** the stick is on the diagonal and the request goes to **the axis other than the previous request**, so a held diagonal alternates between its two directions (this is what lets the player round a corner).
- The request is stored in `$8A` and in `$EE` (for the next pass); with the stick centred it is 0.
- **Verification:** the model equals the ROM routine on 6,000 random pot values for both players, including the out-of-range values near the physical maximum `$E4` where `$C8 - value` wraps; in the live game all 1,057 requests that the routine stored in the traced run equal the model for the pots of that frame (the injected stick windows and the centre elsewhere). Mutating the constant `$C8` is detected.

### 1.3 The rules (loop at `$7153`; F-267)
For the player's position the routine `JunctionDirections` returns the open directions (the junction mask; 0 when the player is not on a point of the 10 x 10 grid). Then:
- **Between junction points** (mask 0): the request is accepted only if it is the **reverse** of the current direction (left/right or up/down); the player then steps.
- **On a junction point:** the request is accepted if it is non-zero, differs from the current direction and is **open** (request AND mask non-zero); the player steps if his (new) direction is open and otherwise stands still (`$E3` = 0).
- A step is one pixel per pass at most (the speed accumulator `$99D6` adds a value from the table `$99FD` selected by `RoundParams` `$5C`/`$5D`; the pass replay in section 2.5 reproduces it exactly).
- **Verification:** the model equals the ROM loop on 4,000 random positions, directions and requests (2,092 on a junction); in the live game the player's direction changes only to the request stored last (7 changes in the traced runs). Mutating the reversal test is detected.

### 1.4 The keys (handler `$85E5`; F-268)
The firmware passes the translated key in A; the handler ignores it unless **10 or more frames** have passed since the last accepted key (`VblCount`, which it clears at every call, even for an ignored key). Then `KeyEvents` is incremented, `KeyCode` stored and:
| Code | Effect |
|---|---|
| `$0A` | toggles `TwoPlayerFlag`, only while `TitleState` is 2 or 4 (the menu states) |
| `$0B` | steps `GameLevel` (add 1, add another 1 when the result is odd and at least 3, wrap to 0 at 13), only in the menu |
| `$0C` | START: `TitleState` = 0, `CLI`, jump to `$8497` (the new game) |
| `$0D` | toggles `PauseFlag` (`$00`/`$FF`), only while `TitleState` is 0 |
| `$0E` | reset: jump to `$8391` |
| others | stored in `KeyCode` and ignored |
**Verification:** the model equals the ROM handler on 3,000 random calls (all codes, debounce counts, states); the key effects were also observed live in Step 30. Mutating the debounce count is detected. The real firmware key translation (which physical key gives which code) is not observed (Not verified, Stage 67).

### 1.5 The hardware inputs (inventory)
The cartridge reads exactly four hardware registers: the collision registers `M1PL` `$C009` and `M2PL` `$C00A` (missile 1 and 2 against players: Pac-Man's missiles against the ghosts, `$88A1/$88A6`), `M2PF` `$C002` (missile 2 against the playfield, `$89A0`; all three in `GameStep`) and the random number `RANDOM` `$E80A` (`UpdateGhostTargets`, ghost 3 only). All other input arrives through the firmware: pots in `$11-$18`, keys through the handler. (F-269)

## 2. Output processing (Stage 64)

### 2.1 The display lists (F-261)
**blank list `$865F`** (24 lines, 0 display-list interrupts)

| Address | Entry | Lines | DLI |
|---|---|---|---|
| `$865F` | 8 blank line(s) | 8 |  |
| `$8660` | 8 blank line(s) | 8 |  |
| `$8661` | 8 blank line(s) | 8 |  |
| `$8662` | jump and wait for vertical blank to $865F | 0 |  |

**title list `$9EDF`** (216 lines, 5 display-list interrupts)

| Address | Entry | Lines | DLI |
|---|---|---|---|
| `$9EDF` | 8 blank line(s) | 8 |  |
| `$9EE0` | 8 blank line(s) | 8 |  |
| `$9EE1` | text 40x8 (mode 2), screen at $2000 | 8 |  |
| `$9EE4` | text 40x8 (mode 2) | 8 |  |
| `$9EE5` | text 20x8 (mode 6), screen at $1C00 | 8 | yes |
| `$9EE8` | text 20x16 (mode 7) | 16 |  |
| `$9EE9` | text 20x16 (mode 7) | 16 |  |
| `$9EEA` | text 20x8 (mode 6) | 8 | yes |
| `$9EEB` | text 20x8 (mode 6) | 8 |  |
| `$9EEC` | text 20x8 (mode 6) | 8 |  |
| `$9EED` | text 20x8 (mode 6) | 8 |  |
| `$9EEE` | text 20x8 (mode 6) | 8 |  |
| `$9EEF` | text 20x8 (mode 6) | 8 | yes |
| `$9EF0` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9EF1` | text 20x8 (mode 6) | 8 | yes |
| `$9EF2` | text 20x8 (mode 6) | 8 |  |
| `$9EF3` | text 20x8 (mode 6) | 8 |  |
| `$9EF4` | text 20x8 (mode 6) | 8 |  |
| `$9EF5` | text 20x8 (mode 6) | 8 |  |
| `$9EF6` | text 20x8 (mode 6) | 8 |  |
| `$9EF7` | text 20x8 (mode 6) | 8 |  |
| `$9EF8` | text 20x8 (mode 6) | 8 |  |
| `$9EF9` | text 20x8 (mode 6) | 8 |  |
| `$9EFA` | text 20x8 (mode 6) | 8 | yes |
| `$9EFB` | text 40x8 4-colour (mode 4), screen at $0F70 | 8 |  |
| `$9EFE` | jump and wait for vertical blank to $9EDF | 0 |  |

**maze list `$9F01`** (224 lines, 4 display-list interrupts)

| Address | Entry | Lines | DLI |
|---|---|---|---|
| `$9F01` | 8 blank line(s) | 8 |  |
| `$9F02` | 8 blank line(s) | 8 |  |
| `$9F03` | text 40x8 (mode 2), screen at $2000 | 8 |  |
| `$9F06` | text 40x8 (mode 2) | 8 | yes |
| `$9F07` | text 40x8 4-colour (mode 4), screen at $0C00 | 8 |  |
| `$9F0A` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F0B` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F0C` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F0D` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F0E` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F0F` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F10` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F11` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F12` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F13` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F14` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F15` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F16` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F17` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F18` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F19` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F1A` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F1B` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F1C` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F1D` | text 40x8 4-colour (mode 4) | 8 | yes |
| `$9F1E` | text 40x8 4-colour (mode 4) | 8 | yes |
| `$9F1F` | text 40x8 4-colour (mode 4) | 8 |  |
| `$9F20` | 8 blank line(s) | 8 | yes |
| `$9F21` | jump and wait for vertical blank to $9F01 | 0 |  |

**Correction of F-071:** the two lists had been named the other way round. The title, menu and game-over screens use `$9EDF` (text lines in modes 6 and 7 and a mode-4 line; 216 lines; 5 display-list interrupts: `DliStep` is 5 in every title image), the maze uses `$9F01` (score line and 23 mode-4 lines; 224 lines; 4 interrupts: `DliStep` is 4 in every game image). The names are now `DisplayListTitle` (`$9EDF`) and `DisplayListMaze` (`$9F01`); the blank list `$865F` (24 lines, no interrupt) is used during start-up. All screen addresses lie in named RAM areas (`ScoreLine`, `GameScreen`, `ScreenBuf`).

### 2.2 The raster timeline (F-262)
The vertical position of the first write of each display-list handler run equals **8 + the scan lines up to and including the flagged entry - 1**: title `47, 87, 127, 143, 215` in all 420 observed frames, maze `39, 207, 215, 231` within one line (the latency of the interrupted instruction; observed `39/40, 207/208, 216, 231`) in all 135 observed frames. The vertical-blank handler writes `CHBASE` at position 251 and the main loop's pass starts at 252.
**title screen, frame 300**

| Vertical position | Register | Value | Written by |
|---|---|---|---|
| 47 | WSYNC | `$3A` | `$85B1` |
| 47 | CHBASE | `$18` | `$85B4` |
| 47 | COLPF2 | `$3A` | `$85B7` |
| 48 | COLPF1 | `$44` | `$85BA` |
| 87 | WSYNC | `$F8` | `$85C3` |
| 87 | CHBASE | `$F8` | `$85C6` |
| 127 | WSYNC | `$30` | `$85C3` |
| 127 | CHBASE | `$30` | `$85C6` |
| 143 | WSYNC | `$F8` | `$85C3` |
| 143 | CHBASE | `$F8` | `$85C6` |
| 215 | WSYNC | `$30` | `$85C3` |
| 215 | CHBASE | `$30` | `$85C6` |
| 251 | CHBASE | `$F8` | `$85D9` |
| 252 | COLPF1 | `$FF` | `$8514` |
| 252 | CHBASE | `$F8` | `$8519` |

**play, frame 1100**

| Vertical position | Register | Value | Written by |
|---|---|---|---|
| 1 | HPOSP3 | `$88` | `$9762` |
| 6 | HPOSP2 | `$70` | `$9762` |
| 12 | HPOSP1 | `$62` | `$9762` |
| 18 | HPOSP0 | `$52` | `$9762` |
| 25 | HPOSM3 | `$52` | `$91F0` |
| 25 | HPOSM2 | `$54` | `$91F5` |
| 25 | HPOSM1 | `$56` | `$91FA` |
| 25 | HPOSM0 | `$58` | `$91FF` |
| 39 | CHBASE | `$30` | `$855F` |
| 40 | WSYNC | `$30` | `$8562` |
| 40 | COLPF1 | `$44` | `$8565` |
| 40 | COLPF2 | `$3A` | `$8568` |
| 207 | WSYNC | `$44` | `$8573` |
| 208 | COLPF1 | `$44` | `$8576` |
| 216 | WSYNC | `$2A` | `$8583` |
| 216 | COLPF0 | `$DA` | `$8586` |
| 216 | COLPF3 | `$2A` | `$8589` |
| 231 | COLPM2 | `$00` | `$8591` |
| 231 | COLPM1 | `$00` | `$8591` |
| 231 | COLPM0 | `$00` | `$8591` |
| 231 | COLPF3 | `$00` | `$8597` |
| 251 | CHBASE | `$F8` | `$85D9` |
| 252 | COLPF1 | `$FF` | `$8514` |
| 252 | CHBASE | `$F8` | `$8519` |
| 259 | HITCLR | `$02` | `$89F4` |

Reading the tables: the handlers change the **character set** (`CHBASE`: `$F8` firmware font, `$30` RAM font B, `$18` RAM font A) and the **colours** (`COLPF0-3`, `COLPM0-2`) down the screen, which is how one 20-column text screen and the maze get several fonts and palettes; in play the last interrupt (position 231) sets the player colours and `COLPF3` to 0 for the lower part of the screen. The main loop's own writes (`COLPF1` = `$FF`, `CHBASE` = `$F8` at 252) and the pass's sprite positions (positions 1-25) fill the rest.

### 2.3 Sprites (F-265)
- **Position registers:** `HPOSP0-3` follow `ActorX[0-3]` (the four ghosts) and the four missiles `HPOSM3..M0` follow `ActorX[4]` at +0, +2, +4, +6 (Step 30): the player is drawn as four missiles side by side.
- **Vertical position:** the sprite memory (one scan line per byte) holds each ghost as **11 rows starting 2 rows below its `ActorY`** and the player as **10 rows starting 3 rows below**; in the recorded game images 80% or more of the objects are at exactly these offsets, the others one or two rows off because they moved after the memory was drawn (images are taken at the vertical-blank entry).
- **Shapes:** the player's 10-byte image in every recorded state is a frame of the table at `$9B54`; the ghost images are assembled from several pieces (their 11-byte rows are not stored contiguously) and are decoded in Stage 70.

### 2.4 Sound and colour
- **Sound:** the audio registers are written by six routines (Steps 30-31): the start jingle `$87D3`, the movement and dot sounds `$8F5F`, `$90C8/$90EE`, the death sound `DeathAnimationStep` `$8E56`, the intermission music `SoundSequencerStep` `$73E3` (a record of `SoundRecords` every fifth call, 60 records) and `SilenceSound`; every write is a static store.
- **Colour:** the shadows (`SDMCTL`, `SDLST`) equal the hardware registers (Step 30); the colours of the screen come from the handlers' tables (`DliColour1/2`, `$55/$56`, `$9C1D`) and are written by the display-list handlers as in section 2.2.

### 2.5 Replay of the output code (F-263, F-264)
The ROM's own code was replayed in the simulator from recorded states and compared with Altirra:
- **One main-loop pass** (including the stick decode, the rules loop, the ghost and score updates, the sprite and sound writes) from the RAM image at one vertical-blank entry reproduces the RAM image at the next one in all 16,384 bytes (outside the 15 handler/firmware addresses) in **8 of 8** passes (eight places in a game with stick input, frames 1,100 to 2,500, 2 to 15 hardware writes each, 163 to 1,627 instructions), and the **hardware writes of the pass** (sprite positions, audio, colours) equal Altirra's in order and value in all 8.
- **The vertical-blank handler and the display-list handler** replayed (four interrupts per frame, taken from the decoded display list) write the same 14 hardware writes in the same order and with the same values as Altirra's in **8 of 8** frames.
This makes the output side a differential-testing target for the reconstruction: a reimplementation can be checked against the replay pass by pass.

## 3. Verification (T-192 to T-201)
`inputproc.py --check` (6), `outputproc.py --check` (6) and `replay.py --check` (3 properties over 8 recorded places) pass; the mutations (a changed stick constant, a changed reversal test, a changed debounce count; a cleared display-list interrupt flag, a changed display-list mode; a changed speed table and a changed stick threshold in the replay) are all detected. Problems found on the way and fixed: images from the injection artefact (F-223) have 8 display-list interrupts and are excluded; the first mutation of the stick threshold (`$A0` to `$B0`) and of one speed-table entry were equivalent mutants for the recorded data and were replaced; the maze raster positions vary by one line, so the property allows one line; the live-direction check needed a smaller minimum count because the player turns rarely.

## 4. Limits
1. The stick model is checked for port 1 in the live game (the injected stick); player 2's controller only in the simulator.
2. The real key translation and the keyboard interrupt are not exercised.
3. The ghost shapes and the maze graphics are not decoded (Stages 69-70); the score line, the life symbols and the texts are described by their areas only.
4. The replay covers 8 passes and 8 frames in the maze display; the title screen's handlers are checked by the raster timeline, not by replay.
