# Runtime behaviour correlation (Stage 60); completes Phase VI

Tool: `tools/correlate.py` (`--check` 12 properties, `--mutations` 5 tests, `--doc` the per-function table below). Inputs are the local runs of Steps 28-31 in `analysis/step29/` (derived material, ADR-0001). Every comparison is between a **dynamic observation** and a **static result or an independent model written from the static analysis**; no property was chosen after seeing it pass (the three that failed on the first run are listed in section 4).

## 1. Scenarios (what was run)
| Run | What | Frames |
|---|---|---|
| title (Step 28) | cold boot, idle title screen | 3,000 |
| play, dumps, regs, bpfire (Step 29) | START at 700, no other input; paths, RAM dumps, register traces, tracepoints | 900-2,500 |
| probe, ioscn, keys, life, fw (Step 30) | stick windows, output, keys, a whole game with no input, firmware entries | 900-4,500 |
| **corr** (new) | START, eight stick windows (left, right, up, down, left, up, right, down), all 135 call sites traced, all zero-page writes with the writing instruction | 2,600 |
| **twop** (new) | key `$0A` before START: a two-player game, to the second player's turn and back | 3,600 |
| **lvl** (new) | key `$0B` three times (level setting 4) before START | 2,500 |
| **clear** and **clear2** (new, scripted) | the dot counter is forced to `$0103` (one dot short of a cleared board) once at frame 1,000 (clear) and again at 1,285 in the next board (clear2); the player then eats one more dot. This is a **memory poke made by the debugger**, labelled as such; the game code that follows is unmodified | 4,200 / 3,400 |
| **seq** (new, scripted) | as clear2 with the audio registers and the sequencer's record index traced | 2,100 |
Every run with injected keys carries the reference write watch (F-223).

## 2. Correlation results (12 properties, all pass)
| # | Property | Result |
|---|---|---|
| 1 | every zero-page or score-line write observed in 8 runs lies inside the static write set of the function that made it (Step 23/24) | 988,188 writes by 51 functions, 0 outside |
| 2 | every observed return belongs to a static `JSR` site of that function | 92 of the 135 sites seen, 0 exceptions |
| 3 | `UpdateGhostTargets` `$9A06` in the running game equals the Step 27 model (every even pass, one ghost, inputs read from the live state) | 535 calls, 0 differ (ghost 3 never left its mode 0 in these runs, so its random branch did not occur) |
| 4 | `JunctionDirections` `$93CF` equals the model (grid lookup, ghost restriction in mode 2) | 2,861 calls (525 on a grid point), 0 differ |
| 5 | `AddScore` `$935C` adds `ScoreAdd` to the score line exactly | 56 calls, 0 differ |
| 6 | `UpdateHighScore` `$8B23` leaves the high score equal to max(player, high score) | 4,660 calls, 0 differ |
| 7 | every main-loop pass calls its subroutines in the static address order and starts with the two `UpdateHighScore` calls | 2,330 passes, 0 out of order (4 of the 5 static sites seen; the fifth is on the pause path) |
| 8 | every round start (`$8DBB`) loads `RoundParams` `$57-$5D` from `LevelParams` column k, row `LevelClass` `$E6`, exactly | 8 rounds in levels 0 and 4, 0 mismatches |
| 9 | in a two-player game the player switches 49 frames after the death delay starts (counter `$2D` from 48), and the second player's life count drops in the same frame | frames 1,819, 1,868, 1,869 |
| 10 | the board-cleared sequence runs as the code says | flag `$2E` set at `$928D` by the 260th dot, 187 frames later `LevelCount` +1 (`$8C9A`), flag cleared (`$8CA4`), lives +1 (`$8C98`) then the round start -1 (`$8D34`) |
| 11 | the sound sequencer `$73E3` runs once per frame in the intermission and plays one record of `SoundRecords` every fifth call, in table order, restarting after 60 records | 592 calls in 592 frames, 120 records, gaps 5 (118 times) and 1 (once, at the wrap), all equal the ROM table |
| 12 | coverage: the union of all scenarios executes **101 of the 107 functions** | list in section 3 |
The three models in properties 3-6 are the ones checked in the simulator in Step 27; here they are checked against the **real game**, with the inputs taken from the traced state at every call.

## 3. What the correlation confirmed, corrected or added (F-240 to F-249)
**Confirmed**
- The ghost, junction, score and high-score routines do what Step 27 described, in the running game (properties 3-6).
- `$38/$39` are the boards cleared by each player (the Step 24 hypothesis): `$38` is incremented at the board change.
- `LevelParams` is the level table: `LevelClass` `$E6` selects a row, seven columns (stride 4) become the round parameters `$57-$5D`; level setting 0 uses row 0 (`$F9,$FA,$FF,$00,$01,$00,$02`), level setting 4 row 2 (`$FA,$FC,$03,$04,$05,$04,$03`).
- The main loop's structure and order (Step 21/23) hold in 2,330 passes.

**Resolved**
- `SoundSequencerStep` (Step 30: "never runs") is the **intermission music**: it runs once per frame in phase 3 of the board-cleared sequence of the second cleared board and plays the 60-record melody twice. The whole first chip's code (`$7200` set-up, `$73E3` sequencer, `$7411-$74F7` animation helpers, `$751C` its display-list handler) belongs to the intermission (cut scene); only `$7000` (the stick decode) is used in play. `$7200` was renamed `IntermissionSetup` (inferred).
- A cleared board: the dot counter is 16 bits per player (`DotsEatenLo` `$3C`, `DotsEatenHi` `$3E`); at `$0104` (260 dots) `BoardCleared` `$2E` is set; `ClearPhase` `$2F` runs 1, 2, 3, 4 (65, 119 and 2 frames; in the second cleared board phase 3 lasts 596 frames, the intermission); the next board starts 187 frames after the first clear. This replaces the Step 30 hypothesis F-235.
- `PlayerSwitchDelay` `$2D` is a general delay counter, used both by the start jingle (`$884C-$8853`) and by the death and player-switch wait (`$8A3A-$8A3E`), set to 48 (`$30`) at level 0 and 64 at level 4.
- A two-player game alternates the players after each death: `CurrentPlayer` `$33` toggles 49 frames after the death, the new player's lives drop, the ghosts restart.

**Not reached (6 functions)** `$8FEA` (81 bytes), `$903B` (4), `$903F` (29), `$905C` (108), `$967B` (60), `$99B1` (37), all in the middle of the ghost, collision and bonus code. Hypothesis: they serve the power pellet, ghost eating and the fruit, which need the player to reach a power pellet. A scripted memory poke could not reach them without changing more of the game state than the dot counter.

## 4. Verification (T-172 to T-181)
`correlate.py --check` (12 properties) and `--mutations` (a static write token removed, a ghost-corner byte changed, a junction mask changed, a score digit changed in the trace, two main-loop calls swapped: each detected by the intended property). Three properties **failed on the first run** and were corrected: the return sites were off by three (the trace logs the call address, not the return address); the entry/return pairing mispaired calls when an entry was not followed by its return (calls entered by a tail jump), so pairing now drops pending calls at the same or a deeper stack level; the main-loop order was first grouped by frame instead of by pass. The debugger's own memory pokes show as writes at `$85D1` and are excluded from the static-write check. `INC` and `DEC` log two writes (the old and the new value).

## 5. Per-function correlation table (all 107 functions)
Columns: static call sites; entries seen in the traced runs (corr and regs: 2,600 + 1,500 frames); executed in any run (path recording or traces); zero-page/score-line addresses written (observed / in the static write set; the static set includes the callees).
| Function | Name | Bytes | Static call sites | Entries seen (corr+regs) | Executed in any run | ZP/line addresses written (observed / static) |
|---|---|---|---|---|---|---|
| `$7000` | - | 419 | 1 | 1569 | yes | 12 / 44 |
| `$7200` | `IntermissionSetup` | 483 | 1 | 0 | yes | 2 / 55 |
| `$73E3` | `SoundSequencerStep` | 46 | 1 | 0 | yes | 1 / 2 |
| `$7411` | - | 12 | 1 | 0 | yes | 0 / 5 |
| `$741D` | - | 45 | 3 | 0 | yes | 0 / 4 |
| `$744A` | - | 1 | 0 | 0 | yes | 0 / 0 |
| `$744B` | - | 31 | 3 | 0 | yes | 0 / 11 |
| `$746A` | - | 3 | 2 | 0 | yes | 0 / 9 |
| `$746D` | - | 77 | 0 | 0 | yes | 4 / 9 |
| `$7470` | - | 60 | 1 | 0 | yes | 2 / 7 |
| `$74AC` | - | 1 | 0 | 0 | yes | 0 / 0 |
| `$74F7` | - | 37 | 2 | 0 | yes | 0 / 2 |
| `$751C` | `DliPlayfieldColours` | 50 | 0 | 0 | yes | 0 / 0 |
| `$8386` | `Start` | 11 | 0 | 0 | yes | 6 / 265 |
| `$8391` | - | 262 | 0 | 0 | yes | 234 / 265 |
| `$8497` | - | 184 | 0 | 0 | yes | 39 / 248 |
| `$854F` | `DliHandler_854F` | 83 | 0 | 0 | yes | 0 / 1 |
| `$85A2` | `DliFontSwitch` | 41 | 0 | 0 | yes | 0 / 1 |
| `$85CB` | `InterruptExit` | 6 | 0 | 0 | yes | 0 / 0 |
| `$85D1` | `VBlankHandler` | 20 | 0 | 0 | yes | 2 / 3 |
| `$85E5` | `KeyboardHandler` | 107 | 0 | 0 | yes | 6 / 270 |
| `$8650` | `SetDisplayListBlank` | 15 | 2 | 2 | yes | 0 / 2 |
| `$8665` | - | 49 | 1 | 2 | yes | 0 / 5 |
| `$8696` | - | 16 | 2 | 870 | yes | 12 / 8 |
| `$86A6` | - | 12 | 0 | 0 | yes | 2 / 5 |
| `$86B2` | - | 26 | 2 | 0 | yes | 12 / 17 |
| `$86CC` | `DecoderB` | 52 | 2 | 1154 | yes | 1 / 5 |
| `$8700` | `StreamReadAdvance` | 2 | 1 | 136 | yes | 0 / 2 |
| `$8702` | `StreamAdvance` | 6 | 4 | 1988 | yes | 2 / 2 |
| `$8708` | - | 1 | 0 | 0 | yes | 0 / 0 |
| `$8709` | `StreamStore` | 9 | 6 | 3778 | yes | 2 / 2 |
| `$8712` | `StreamHighNibble` | 7 | 1 | 118 | yes | 0 / 0 |
| `$8719` | - | 186 | 1 | 868 | yes | 2 / 46 |
| `$87D3` | - | 814 | 1 | 2692 | yes | 21 / 207 |
| `$8A33` | - | 240 | 1 | 1 | yes | 7 / 66 |
| `$8B23` | `UpdateHighScore` | 34 | 2 | 7120 | yes | 3 / 1 |
| `$8B45` | - | 15 | 1 | 2692 | yes | 0 / 5 |
| `$8B54` | - | 101 | 1 | 3217 | yes | 4 / 5 |
| `$8BB9` | - | 40 | 1 | 1569 | yes | 0 / 2 |
| `$8BEC` | - | 60 | 1 | 1569 | yes | 0 / 2 |
| `$8C28` | - | 19 | 2 | 1797 | yes | 1 / 1 |
| `$8CB1` | - | 123 | 2 | 3 | yes | 4 / 9 |
| `$8D2C` | - | 10 | 1 | 3 | yes | 2 / 12 |
| `$8D36` | - | 45 | 1 | 5 | yes | 0 / 3 |
| `$8D63` | - | 3 | 1 | 1 | yes | 0 / 2 |
| `$8D66` | - | 4 | 1 | 3 | yes | 0 / 1 |
| `$8D6A` | - | 11 | 1 | 3 | yes | 0 / 1 |
| `$8D75` | - | 38 | 1 | 2692 | yes | 1 / 7 |
| `$8D93` | - | 6 | 3 | 0 | yes | 0 / 3 |
| `$8D99` | - | 10 | 0 | 0 | yes | 0 / 3 |
| `$8DAB` | - | 6 | 3 | 955 | yes | 0 / 3 |
| `$8DB1` | - | 9 | 0 | 0 | yes | 0 / 3 |
| `$8DBA` | - | 1 | 0 | 0 | yes | 0 / 0 |
| `$8DBB` | - | 76 | 3 | 3 | yes | 169 / 18 |
| `$8E07` | - | 17 | 1 | 2 | yes | 4 / 16 |
| `$8E18` | - | 28 | 1 | 2 | yes | 0 / 12 |
| `$8E34` | - | 16 | 1 | 4 | yes | 8 / 4 |
| `$8E44` | - | 18 | 2 | 5 | yes | 3 / 1 |
| `$8E56` | - | 176 | 1 | 537 | yes | 9 / 10 |
| `$8F5E` | - | 1 | 0 | 0 | yes | 0 / 0 |
| `$8F5F` | - | 210 | 1 | 1569 | yes | 4 / 13 |
| `$8FEA` | - | 81 | 1 | 0 | **no** | 0 / 4 |
| `$903B` | - | 4 | 0 | 0 | **no** | 0 / 0 |
| `$903F` | - | 29 | 1 | 0 | **no** | 0 / 8 |
| `$905C` | - | 108 | 0 | 0 | **no** | 0 / 7 |
| `$90C8` | - | 38 | 1 | 1569 | yes | 2 / 2 |
| `$90EE` | - | 3 | 0 | 0 | yes | 0 / 0 |
| `$90F1` | - | 1 | 0 | 0 | yes | 0 / 0 |
| `$90F2` | `SilenceSound` | 11 | 8 | 14 | yes | 0 / 0 |
| `$90FD` | `ClearSpriteMemory` | 7 | 2 | 3 | yes | 0 / 5 |
| `$9104` | `FillSpritePages` | 19 | 1 | 768 | yes | 0 / 5 |
| `$9117` | - | 11 | 1 | 3 | yes | 0 / 1 |
| `$9122` | `CopyMasterToScreen` | 30 | 2 | 6 | yes | 0 / 4 |
| `$9140` | `SaveScreenToBackupA` | 30 | 2 | 4 | yes | 0 / 4 |
| `$915E` | `SaveScreenToBackupB` | 30 | 2 | 4 | yes | 0 / 4 |
| `$917C` | - | 147 | 2 | 1572 | yes | 5 / 6 |
| `$920F` | - | 9 | 2 | 7860 | yes | 0 / 1 |
| `$9218` | - | 12 | 0 | 0 | yes | 1 / 1 |
| `$9224` | - | 262 | 1 | 735 | yes | 12 / 29 |
| `$935C` | `AddScore` | 115 | 3 | 67 | yes | 19 / 10 |
| `$93CF` | `JunctionDirections` | 71 | 3 | 4357 | yes | 1 / 1 |
| `$94F7` | - | 22 | 1 | 2109 | yes | 0 / 5 |
| `$9502` | - | 39 | 2 | 132 | yes | 1 / 5 |
| `$9534` | - | 4 | 0 | 0 | yes | 0 / 1 |
| `$9538` | - | 112 | 1 | 1572 | yes | 0 / 9 |
| `$95A8` | - | 139 | 1 | 1572 | yes | 2 / 23 |
| `$9633` | - | 27 | 2 | 120 | yes | 6 / 11 |
| `$964E` | - | 13 | 0 | 0 | yes | 3 / 10 |
| `$9667` | - | 6 | 2 | 120 | yes | 0 / 15 |
| `$966D` | - | 4 | 0 | 0 | yes | 0 / 15 |
| `$9671` | - | 6 | 2 | 64 | yes | 0 / 15 |
| `$9677` | - | 4 | 0 | 0 | yes | 0 / 15 |
| `$967B` | - | 60 | 1 | 0 | **no** | 0 / 15 |
| `$96AB` | - | 49 | 1 | 403 | yes | 3 / 15 |
| `$96DC` | - | 32 | 1 | 576 | yes | 3 / 4 |
| `$96FC` | - | 138 | 2 | 1572 | yes | 4 / 6 |
| `$9786` | - | 39 | 1 | 868 | yes | 1 / 3 |
| `$97B4` | - | 158 | 2 | 160 | yes | 14 / 5 |
| `$985B` | - | 86 | 1 | 1569 | yes | 7 / 4 |
| `$98CD` | - | 22 | 1 | 3 | yes | 1 / 1 |
| `$98E3` | - | 62 | 4 | 4974 | yes | 15 / 3 |
| `$9921` | - | 51 | 1 | 1610 | yes | 2 / 2 |
| `$9972` | - | 63 | 1 | 6288 | yes | 1 / 10 |
| `$99B1` | - | 37 | 1 | 0 | **no** | 0 / 10 |
| `$99D6` | - | 12 | 2 | 4553 | yes | 1 / 2 |
| `$99E2` | - | 27 | 1 | 4552 | yes | 5 / 1 |
| `$9A06` | `UpdateGhostTargets` | 206 | 1 | 1660 | yes | 8 / 8 |


## 6. Limits
1. Six functions never ran; the power pellet, ghost eating and fruit behaviour are unobserved.
2. Property 3 did not exercise the random branch of ghost 3.
3. The scripted board clear changes the dot counter by a debugger write; it shows what the code does from that state, not that a player can reach it by play within these runs.
4. The correlation uses 8 runs of one emulator; the static findings that have no run behind them (above all the 6 functions and the real keyboard path) stay as stated in their own documents.

**Update (Step 34):** with the scripted power-pellet run all 107 functions have executed; the six functions listed as not reached in section 3 are the pellet, frightened-ghost and ghost-eating routines (`docs/state-and-algorithms.md`).
