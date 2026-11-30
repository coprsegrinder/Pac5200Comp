# Initialisation and the main execution loop (Stages 61-62)

Tools: `tools/startup.py` (the start-up replayed in the 6502 simulator and compared with Altirra: `--check` 4 properties, `--mutations` 2, `--doc` the phase tables below), `tools/mainloop.py` (the pass structure checked against the traced game: `--check` 7 properties, `--mutations` 3, `--doc` the timing table, `--gamestep` the call table), `tools/dynamic.py` (new scenarios `init1`, `init2`, `cycles`). Run results are derived material and stay local (ADR-0001). Addresses are program addresses; names are inferred (ADR-0005).

## 1. Initialisation (Stage 61)

### 1.1 The five initialisation events
| Event | Entry | What is (re)initialised | What survives |
|---|---|---|---|
| Power on / firmware hand-over | `Start` `$8386` | everything below, including the six high-score digits | nothing of the game |
| Reset key (`$0E`) | `$8391` (called by the key handler) | the same, **except the high-score digits** (the entry skips the loop that clears them) | the high score |
| START on the title screen (`$0C`) | `$860C` sets `TitleState` 0, then `$8497` | the game block `$28-$47`, the stack, `$0400-$041F`, the screens from the master copy, then `NewGameSetup` and `RoundSetup` | fonts, decoded screens, vectors, high score |
| Round start (after a death, and at a board change) | `RoundSetup` `$8DBB` | the sprite memory, **`$5E-$FF` (including `PassCounter`)**, `RoundParams` from `LevelParams`, ghost modes, positions | lives, score, board counters, level |
| Level setting (`$0B`) / players (`$0A`) | key handler | only `GameLevel` / `TwoPlayerFlag` (title screen only) | everything else |

### 1.2 The order of the start-up (what must come first)
1. `SEI`, interrupts off at the chip (`NMIEN` = 0) and the decimal flag clear before anything else.
2. The display list is pointed at a blank list (`SetDisplayListBlank`) **before** DMA is enabled, so no garbage is drawn while RAM is cleared.
3. The vectors `VVBLKD` (`$85D1`) and `VKYBDF` (`$85E5`) are installed **before** `NMIEN` = `$C0` and `IRQEN` = `$40` enable the interrupts.
4. `CLI` comes **before** the long clears and the stream decoders: vertical blanks and display-list interrupts run during the first 6 frames (they write only `DliStep`, `FrameWait`, `VblCount` and the colour shadows, so the clears are not disturbed).
5. Zero page `$20-$FF` is cleared after the video set-up (the firmware has cleared it at reset as well, F-216).
6. `TitleState` = 1 and `$25` = `$FF` are set, then the three compressed streams are unpacked (`$0800` 920 bytes, `$3000` 808 bytes, `$1808` 160 bytes) and 32 glyph bytes copied into the RAM font.
7. `$8497` (shared with the START path) clears the game block and the stack, builds `ScreenBuf` and the two backups from the master copy and loads the DLI colour table.
8. If `TitleState` is not 0 the game goes straight to the main loop (title screen); otherwise (START) it waits one vertical blank, installs the game's display list (`$9F01`), `VDSLST` (`$854F`) and `PRIOR` = `$11`, and runs the round and new-game set-up.

### 1.3 The replay (every instruction from the hand-over to the first pass)
The tool runs the ROM's own start-up code in the simulator from the state observed at the hand-over (Step 28: A=`$02`, X=`$FF`, Y=`$1B`, frame 260) and, for path B, from the title screen of frame 699 after the START key. The simulator has no interrupts and no chips; the comparison with Altirra at the same point (the first arrival at `$850B`) leaves out exactly the 15 addresses that the interrupt handlers or the firmware write (`DliStep`, `FrameWait`, `VblCount`, the colour shadows, `RTCLOK`, `ATRACT`, `PCOLR0`, the pots).
### Path A: firmware hand-over (`$8386`) to the first pass of the title screen
| From | To | What happens | Instructions | Bytes changed (RAM image, by area) | Hardware writes |
|---|---|---|---|---|---|
| `$8387` | `$8391` | clear the six high-score digits (power-on only; the reset key enters at the next address) | 20 | ScoreLine 6 | - |
| `$8391` | `$83D4` | video and interrupt set-up: display list blank, vectors VVBLKD/VKYBDF, SKCTL, DMACTL shadow, GRACTL, PMBASE, CONSOL, NMIEN, IRQEN, then `CLI` | 36 | firmware zero page $00-$1F 4; RAM vectors 4 | NMIEN=$00, DLISTL=$5F, DLISTH=$86, SKCTL=$02, GRACTL=$03, PMBASE=$20, CONSOL_W=$04, NMIEN=$C0, IRQEN=$40 |
| `$83D4` | `$83FD` | clear the score line, both RAM character sets ($1800 and $3000, 1 KB each) | 3722 | RamFontA 512; ScoreLine 164; RamFontB 144 | - |
| `$83FD` | `$8408` | copy the text "HIGH SCORE" into the score line | 41 | ScoreLine 9 | - |
| `$8408` | `$8411` | clear zero page $20-$FF | 674 | - | - |
| `$8411` | `$8418` | TitleState = 1; `$25` = PassCounter - 1 | 4 | game zero page $20-$FF 2 | - |
| `$8418` | `$8466` | decoder A: compressed stream 1 into the title master screen $0800 (920 bytes) | 10093 | TitleMaster 823; game zero page $20-$FF 5 | - |
| `$8466` | `$848C` | decoder B twice: stream 2 into the RAM font $3000 (808 bytes), stream 3 into $1808 (160 bytes) | 15546 | RamFontB 572; RamFontA 116; game zero page $20-$FF 5 | - |
| `$848C` | `$8497` | copy 32 glyph bytes into the RAM font $18A8 | 129 | RamFontA 28 | - |
| `$8497` | `$84C7` | new game or title: clear the game block $28-$47, reset the stack, silence the sound, clear $0400, LevelCount = GameLevel, build the screen from the master copy and the two backups, DLI colour table | 7934 | BackupA 827; ScreenBuf 823; BackupB 823; Block0400 16; game zero page $20-$FF 9 | AUDC4=$00, AUDF4=$00, AUDC3=$00, AUDF3=$00, AUDC2=$00, AUDF2=$00, AUDC1=$00, AUDF1=$00 |
| `$84C7` | `$8507` | title branch: `TitleState` is not 0, skip the game set-up | 2 | - | - |
| `$8507` | `$850B` | enter the main loop (`FrameWait` = $FF) | 2 | game zero page $20-$FF 1 | - |
Total 38203 instructions.

### Path B: START on the title screen (`$860C` -> `$8497`) to the first pass of the game
| From | To | What happens | Instructions | Bytes changed (RAM image, by area) | Hardware writes |
|---|---|---|---|---|---|
| `$8497` | `$84A1` | clear the game block $28-$47 and reset the stack (`TXS`) | 99 | - | - |
| `$84A1` | `$84C7` | silence the sound, clear $0400-$041F, LevelCount = GameLevel, rebuild the screen from the master copy and the two backups, DLI colour table | 7835 | ScreenBuf 159 | AUDC4=$00, AUDF4=$00, AUDC3=$00, AUDF3=$00, AUDC2=$00, AUDF2=$00, AUDC1=$00, AUDF1=$00 |
| `$84C7` | `$84CF` | TitleState is 0: set `FrameWait` and wait for one vertical blank | 4 | - | - |
| `$84D3` | `$84F0` | display list $9F01, `VDSLST` = DLI handler $854F, PRIOR = $11 | 12 | firmware zero page $00-$1F 2; RAM vectors 1 | DLISTL=$01, DLISTH=$9F, PRIOR=$11 |
| `$84F0` | `$84F3` | round set-up `$8DBB`: clear the sprite memory, clear `$5E-$FF`, ghost modes, LevelParams into RoundParams, ghost mode 2, the ten-byte block `$9BB2` into `$5E-$71`, sprite colour | 2449 | PmMissiles 128; PmPlayer0 128; PmPlayer1 128; PmPlayer2 128; PmPlayer3 128; game zero page $20-$FF 32; firmware zero page $00-$1F 6 | HITCLR=$30 |
| `$84F3` | `$84F6` | new-game set-up `$8E07`: lives 3 for both players, LevelCount from GameLevel, redraw the maze, per-player counters ($3A=15, $48=0, dots 0), silence | 2683 | game zero page $20-$FF 7; ScreenBuf 3 | AUDC4=$00, AUDF4=$00, AUDC3=$00, AUDF3=$00, AUDC2=$00, AUDF2=$00, AUDC1=$00, AUDF1=$00, AUDC4=$00, AUDF4=$00, AUDC3=$00, AUDF3=$00, AUDC2=$00, AUDF2=$00, AUDC1=$00, AUDF1=$00 |
| `$84F6` | `$8503` | draw the screen for one player (`$8696`) or two (`$86B2`) | 52 | - | - |
| `$8503` | `$8507` | `$24` = 2 | 2 | game zero page $20-$FF 1 | - |
| `$8507` | `$850B` | enter the main loop | 2 | game zero page $20-$FF 1 | - |
Total 13138 instructions.


**Result (F-251, F-252).** Path A (38,203 instructions) and path B (13,138 instructions) both end at `$850B` with a RAM image **identical to Altirra's in all 16,384 bytes** apart from those 15 addresses, and the **hardware writes** of the start-up code (17 on path A, 28 on path B) equal Altirra's in order and value. Path A reaches the main loop in frame 266 (6 frames after the hand-over); path B in frame 704 (4 frames after START at 700, including the frame wait at `$84CF`).

### 1.4 What the initialisation establishes (for the port)
- **Video:** `SDMCTL` `$3E`, `PMBASE` `$20`, `GRACTL` 3, `CONSOL` 4, `SKCTL` 2, `NMIEN` `$C0`, `IRQEN` `$40`; display list `$865F` (blank) and later `$9F01`; `PRIOR` `$11` in the game.
- **Resources:** the title master screen (`$0800`), the RAM fonts (`$1800`, `$3000`) and `ScreenBuf` with two backups (`$1000`, `$1400`) exist after path A; the maze and sprites are built when a game starts.
- **Variables:** all zero except `TitleState`, `$25`, `FrameWait` and the decoder pointers after path A; after path B in addition lives 3/3, `LevelCount`, `RoundParams` (`$57-$5D`), ghost mode 2, the block `$9BB2` in `$5E-$71`, the per-player counters (`$3A` = 15) and `$24` = 2.
- **`PassCounter` is not a free-running counter:** every round set-up clears it (observed 178 to 0 at frame 703 and 114 to 1 at frame 1,842).

## 2. The main execution loop (Stage 62)

### 2.1 Structure
```
MainLoop ($850B):
  wait until FrameWait = 0            ; the vertical-blank handler clears it once per frame
  FrameWait = $FF ; S = $FF (TXS)     ; the stack is reset at every pass
  COLPF1 = $FF ; CHBASE = $F8
  if PauseFlag:  SilenceSound ; goto MainLoop
  UpdateHighScore(player 1) ; UpdateHighScore(player 2)
  if $28 = 0: ATRACT = X            ; keeps the firmware's attract colours off
  PassCounter += 1
  if TitleState <> 0:  TitleStep ; goto MainLoop         ; $8719
  GameStep ; if $C3 = 0: $8B45 ; goto MainLoop           ; $87D3
```
`TitleStep` dispatches on `TitleState`: 1 builds the title screen (clears the screen lines, writes the texts, advances to 2), 2 is the menu (the key handler changes the player count and level), 3 is the game-over display (a delay counter `$26`, then the screen is rebuilt and the state advances), 4 behaves like 2 again. `GameStep` is the whole game: see 2.4.

### 2.2 The handshake with the interrupts
The vertical-blank handler (`$85D1`) clears `FrameWait` once per frame; the main loop sets it to `$FF` at the start of each pass and polls it. So **one pass runs per frame**, and a pass that took longer than a frame would simply start the next pass one frame late. The display-list handlers run about five times per frame (F-208) and change colours and the character set down the screen; they do not call the main code.

### 2.3 Timing (cycles measured with Altirra's CPU clock; F-255)
| Phase | Passes | Mean CPU cycles used | Maximum used | Mean cycles per pass period | Mean share | Largest share |
|---|---|---|---|---|---|---|
| title screen (TitleState 2) | 434 | 1763 | 7543 | 21240 | 8.4% | 35.8% |
| new game set-up and start jingle | 260 | 404 | 5648 | 17439 | 2.3% | 32.4% |
| play, first board | 511 | 1168 | 26369 | 17456 | 6.6% | 99.1% |
| board-cleared sequence and intermission (second clear) | 3 | 4830923 | 14477624 | 4837478 | 62.8% | 100.0% |
| play, third board | 127 | 2788 | 6039 | 17438 | 16.0% | 34.6% |

Frame lengths in CPU cycles differ with the display (about 17,400 in play, 21,200 on the title screen, about 26,600 while the display is blank during the board change) because ANTIC steals cycles. In play a pass uses 6-16% of its frame on average; the busiest pass outside the intermission uses 99.1% of its frame: it is the new-board pass at frame 1,186 (`RoundSetup` and the screen rebuild in one pass). The intermission is the exception to "one pass per frame": it runs inside **one** pass of about 595 frames (F-259), during which the main loop (and with it `UpdateHighScore`) does not run.

### 2.4 `GameStep` (`$87D3`, 1,255 bytes) in the traced game
The calls made from the routine in 1,896 traced passes (from START to frame 2,600 in the scenario with stick input; "per pass" is the share of those passes, which include the start jingle and the death passes):
| Call site | Callee | Name | Calls | Per pass |
|---|---|---|---|---|
| `$87D3` | `$8D75` | - | 1896 | 100% |
| `$8832` | `$8D6A` | - | 1638 | 86% |
| `$883D` | `$8A33` | - | 1 | 0% |
| `$885C` | `$94F7` | - | 1572 | 83% |
| `$8863` | `$8E56` | `DeathAnimationStep` | 501 | 26% |
| `$8870` | `$95A8` | - | 1071 | 56% |
| `$8873` | `$9538` | - | 1071 | 56% |
| `$8991` | `$90F2` | `SilenceSound` | 2 | 0% |
| `$89F1` | `$935C` | `AddScore` | 1071 | 56% |
| `$89FC` | `$8F5F` | - | 1069 | 56% |
| `$89FF` | `$985B` | - | 1069 | 56% |
| `$8A02` | `$8BB9` | - | 1069 | 56% |
| `$8A09` | `$90C8` | - | 1069 | 56% |
| `$8A0C` | `$8BEC` | - | 1069 | 56% |
| `$8A0F` | `$8C28` | - | 1069 | 56% |
| `$8A12` | `$96FC` | - | 1069 | 56% |
| `$8A15` | `$917C` | - | 1069 | 56% |
| `$8A18` | `$7000` | - | 1115 | 59% |
| `$8A1B` | `$9921` | - | 1109 | 58% |
| `$8A24` | `$96AB` | - | 1069 | 56% |
| `$8A27` | `$9A06` | `UpdateGhostTargets` | 1069 | 56% |
| `$8A2C` | `$9972` | - | 4277 | 226% |
(1896 GameStep passes traced)

Reading the table: every pass first calls `$8D75` (a sixteenth-pass task: it works only when `PassCounter` mod 16 is 0, F-258); in play (56% of the traced passes) it then runs, in address order, the score update (`AddScore`, every pass, adding the digits that the eating code left in `ScoreAdd`), the sound routines (`$8F5F`, `$90C8`), the stick decode (`$7000`), the ghost-target update (`UpdateGhostTargets`, which acts on even passes only) and four calls of `$9972` per pass (probably one per moving object: Hypothesis); during the death sequence `DeathAnimationStep` is called instead of the play routines.

### 2.5 Periodic work
The routines `$8C28` and `$8D75` do their work only in passes with `PassCounter` mod 16 = 0 (178 and 117 observed writes, all in that residue); the sound sequencer counts its own calls (every fifth, F-242). The remaining gates found statically in Step 27 (`$95A8` every fourth pass, `$94F7` every sixteenth) were not exercised on a distinguishable write in these runs.

## 3. Verification (T-182 to T-191)
- `startup.py --check`: four properties (RAM and hardware writes, both paths) pass; `--mutations`: a changed `PMBASE` value and a changed stream address are both detected.
- `mainloop.py --check`: seven properties pass (one pass per frame with the two exceptions, no overrun, pass end sites, the busiest pass below 100%, `PassCounter` +1 per pass and cleared only at round set-ups, stack at `$FF` after all 6,990 calls from the loop, the sixteenth-pass routines); `--mutations`: three detected.
- The first version of the cycle run lost its data because the debugger was too slow with an extra write watch and was ended by the time limit; the repeat without the watch gave the data above. The first version of the pass check compared frame numbers (a pass starts in the vertical blank and ends in the next frame number); it now compares cycles.

## 4. Limits
1. Only the start-up paths A and B are replayed. The reset-key path and the round start after a death are described from the code and the observed writes, not replayed.
2. The simulator ignores interrupts; the 15 excluded addresses are justified statically (the handlers' write sets) and by the observed values (`VblCount`, `DliStep` and `FrameWait` differ by the few handler runs).
3. `GameStep`'s internal structure is shown by its calls only; most of its callees are still unnamed (Stages 63-66).
4. Timing is Altirra's CPU clock; a real console may differ slightly in DMA stealing.
