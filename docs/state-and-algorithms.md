# Internal state management and core algorithms (Stages 65-66)

Tools: `tools/states.py` (the state machines checked against nine traced runs: `--check` 4 properties, `--mutations` 3, `--doc` the transition tables), `tools/gamealgo.py` (the movement, steering, timing, eating and collision rules as models checked against the ROM in the simulator and the live game: `--check` 12 properties, `--mutations` 7), `tools/dynamic.py` (new scenario `pellet`). Run results are derived material and stay local (ADR-0001). Addresses are program addresses; names are inferred (ADR-0005). **Scripted pokes** (debugger writes that put the game in a state; every one is labelled): the dot counter (board clear, Step 31) and, new in this step, the player's position next to a power pellet and a ghost's position onto the player's.

## 1. Internal state management (Stage 65)

### 1.1 What is state, and where it lives
- **Game-wide state** (zero page `$20-$FF`, all cleared at the game start): `TitleState` (what the game is doing), `TwoPlayerFlag`, `GameLevel` (menu setting), `CurrentPlayer`, `PauseFlag`, `PassCounter`.
- **Per-player state** (two-element arrays): `PlayerLives` `$34`, `ExtraLifeAwarded` `$36`, `LevelCount` `$38`, `PelletMask` `$3A`, `DotsEatenLo/Hi` `$3C/$3E`, the score lines; `CurrentPlayer` selects the element and the controller.
- **Per-round state** (cleared by `RoundSetup`, `$5E-$FF`): object positions and directions (`ActorX/Y/Dir`, `$63-$71`), `GhostMode` `$AC`, the schedule (`ScheduleTick/Second`, `PhaseFlag`), the speed accumulators (`SpeedAccum` `$8E`), `FrightenedTime`, `DeathPhase`, `RoundParams` `$57-$5D` (loaded from `LevelParams`).
- **Interrupt-shared state:** `FrameWait`, `VblCount`, `DliStep` (the interrupts write them; the main loop reads), `KeyCode/KeyEvents` and `TitleState`/`TwoPlayerFlag`/`GameLevel`/`PauseFlag` (the key handler writes them, the main loop reads). The key handler's START and reset jump out of the interrupt into the start-up code; the main loop's `TXS` at every pass and the start-up's `TXS` make that safe.

### 1.2 The state machines
Twelve variables carry a state machine. Each table lists every transition observed in nine traced runs (a game with no input, with stick input, two players, a level setting, two board clears with the intermission, the scripted power pellet), the instruction that made it and whether the code allows it; transitions allowed but never observed are marked.
**TitleState** `$21`: 0 game, 1 start-up, 2 menu, 3 game over, 4 menu after game over

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 1 | 9 | `$8411` | yes |
| 0 | 3 | 1 | `$8B1B` | yes |
| 1 | 0 | 0 | - | yes (not observed) |
| 1 | 2 | 9 | `$8757` | yes |
| 2 | 0 | 8 | `$860C` | yes |
| 2 | 1 | 0 | - | yes (not observed) |
| 3 | 1 | 0 | - | yes (not observed) |
| 3 | 4 | 1 | `$8757` | yes |
| 4 | 0 | 0 | - | yes (not observed) |
| 4 | 1 | 0 | - | yes (not observed) |

**PauseFlag** `$79`: $00 running, $FF paused (game only)

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 255 | 1 | `$861A` | yes |
| 255 | 0 | 1 | `$861A` | yes |

**CurrentPlayer** `$33`: 0 or 1; toggles after a death in a two-player game

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 1 | 1 | `$8A91` | yes |
| 1 | 0 | 1 | `$8A67` | yes |

**TwoPlayerFlag** `$22`: 0 one player, 1 two players (menu only)

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 1 | 2 | `$862A` | yes |
| 1 | 0 | 1 | `$862A` | yes |

**BoardCleared** `$2E`: 1 from the 260th dot until the next board starts

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 1 | 3 | `$928D` | yes |
| 1 | 0 | 3 | `$8CA4` | yes |

**ClearPhase** `$2F`: 0 none, 1-4 the phases of the board-cleared sequence

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 1 | 3 | `$8C46` | yes |
| 1 | 2 | 3 | `$8C46` | yes |
| 2 | 3 | 3 | `$8C46` | yes |
| 3 | 4 | 3 | `$8C90` | yes |
| 4 | 0 | 3 | `$8CA6` | yes |

**PhaseFlag $E7** `$E7`: 0 scatter (ghosts go to their corners), 1 chase

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 1 | 15 | `$989B` | yes |
| 1 | 0 | 9 | `$8DC0` | yes |

**GhostMode[0]** `$AC`: 0 in the house, 2 active, $80/$82 frightened (in the house / active), $42 eaten, $44 and 4 returning

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 2 | 19 | `$8DF2` | yes |
| 0 | 128 | 0 | - | yes (not observed) |
| 2 | 0 | 12 | `$8DC0` | yes |
| 2 | 130 | 1 | `$9343` | yes |
| 4 | 0 | 0 | - | yes (not observed) |
| 4 | 2 | 1 | `$9649` | yes |
| 66 | 0 | 0 | - | yes (not observed) |
| 66 | 68 | 1 | `$95DA` | yes |
| 68 | 0 | 0 | - | yes (not observed) |
| 68 | 4 | 1 | `$965F` | yes |
| 128 | 0 | 0 | - | yes (not observed) |
| 128 | 130 | 0 | - | yes (not observed) |
| 130 | 0 | 0 | - | yes (not observed) |
| 130 | 2 | 0 | - | yes (not observed) |
| 130 | 66 | 1 | `$88D2` | yes |

**GhostMode[1]** `$AD`: as above

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 2 | 14 | `$9649` | yes |
| 0 | 128 | 1 | `$9343` | yes |
| 2 | 0 | 9 | `$8DC0` | yes |
| 2 | 130 | 0 | - | yes (not observed) |
| 4 | 0 | 0 | - | yes (not observed) |
| 4 | 2 | 0 | - | yes (not observed) |
| 66 | 0 | 0 | - | yes (not observed) |
| 66 | 68 | 0 | - | yes (not observed) |
| 68 | 0 | 0 | - | yes (not observed) |
| 68 | 4 | 0 | - | yes (not observed) |
| 128 | 0 | 0 | - | yes (not observed) |
| 128 | 130 | 1 | `$9649` | yes |
| 130 | 0 | 0 | - | yes (not observed) |
| 130 | 2 | 0 | - | yes (not observed) |
| 130 | 66 | 0 | - | yes (not observed) |

**GhostMode[2]** `$AE`: as above

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 2 | 14 | `$9649` | yes |
| 0 | 128 | 1 | `$9343` | yes |
| 2 | 0 | 9 | `$8DC0` | yes |
| 2 | 130 | 0 | - | yes (not observed) |
| 4 | 0 | 0 | - | yes (not observed) |
| 4 | 2 | 0 | - | yes (not observed) |
| 66 | 0 | 0 | - | yes (not observed) |
| 66 | 68 | 0 | - | yes (not observed) |
| 68 | 0 | 0 | - | yes (not observed) |
| 68 | 4 | 0 | - | yes (not observed) |
| 128 | 0 | 0 | - | yes (not observed) |
| 128 | 130 | 1 | `$9649` | yes |
| 130 | 0 | 0 | - | yes (not observed) |
| 130 | 2 | 0 | - | yes (not observed) |
| 130 | 66 | 0 | - | yes (not observed) |

**GhostMode[3]** `$AF`: as above

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 2 | 4 | `$9649` | yes |
| 0 | 128 | 1 | `$9343` | yes |
| 2 | 0 | 4 | `$8DC0` | yes |
| 2 | 130 | 0 | - | yes (not observed) |
| 4 | 0 | 0 | - | yes (not observed) |
| 4 | 2 | 0 | - | yes (not observed) |
| 66 | 0 | 0 | - | yes (not observed) |
| 66 | 68 | 0 | - | yes (not observed) |
| 68 | 0 | 0 | - | yes (not observed) |
| 68 | 4 | 0 | - | yes (not observed) |
| 128 | 0 | 0 | - | yes (not observed) |
| 128 | 130 | 0 | - | yes (not observed) |
| 130 | 0 | 0 | - | yes (not observed) |
| 130 | 2 | 0 | - | yes (not observed) |
| 130 | 66 | 0 | - | yes (not observed) |

**DeathPhase $CB** `$CB`: 0 none, 1-6 the phases of the death sequence

| From | To | Observed | Written by | Allowed by the code |
|---|---|---|---|---|
| 0 | 1 | 12 | `$8998` | yes |
| 1 | 2 | 12 | `$8E66` | yes |
| 2 | 3 | 12 | `$8E8D` | yes |
| 3 | 4 | 171 | `$8EDC` | yes |
| 4 | 3 | 160 | `$8EDC` | yes |
| 4 | 5 | 11 | `$8EF9` | yes |
| 5 | 6 | 11 | `$8EF9` | yes |
| 6 | 0 | 9 | `$8DC0` | yes |

All 573 observed transitions are allowed ones, and every write of a state variable is made by a function whose static write set contains it. The lives change only by +1 (a cleared board) or -1 (a round start) after being set to 3 at the game start.

**Reading the machines**
- **Game:** `TitleState` 1 (start-up) -> 2 (menu) -> START -> 0 (game) -> last life lost -> 3 (game over) -> 4 (menu again) -> START -> 0; the reset key leads back to 1 from anywhere.
- **Round:** START -> `RoundSetup` -> jingle -> play -> death (`DeathPhase` 1-6) -> next round (`PlayerLives` -1) or game over; a cleared board runs `ClearPhase` 1-4 (the intermission inside phase 3 after the second board) and starts the next board with `LevelCount` +1 and one life more.
- **Ghosts:** 0 in the house -> 2 active when released (`$9649`); a pellet makes active ghosts `$82` and house ghosts `$80`; a frightened ghost that is eaten becomes `$42`, then `$44` and `$04` on its way home and `$02` again when released; ghost 3 never left the house in the traced runs (its transitions are listed from the code).
- **Phase:** `PhaseFlag` toggles by the schedule of section 2.3 and is cleared by `RoundSetup`.

### 1.3 Events and who handles them
| Event | Detected by | Handled by | State it changes |
|---|---|---|---|
| vertical blank | firmware, then `$85D1` | `VBlankHandler` | `FrameWait`, `DliStep`, `VblCount`; wakes the main loop |
| display-list interrupt | ANTIC, `$854F`/`$85A2` | the DLI handler | fonts and colours only (no game state except `DliStep`) |
| key | firmware keyboard IRQ, `$85E5` | `KeyboardHandler` | `KeyCode`, `KeyEvents`, `TitleState`, `TwoPlayerFlag`, `GameLevel`, `PauseFlag` |
| stick | read each pass | `MovePlayer` `$7000` | `RequestedDir`, `ActorDir[4]`, the player's position |
| dot / pellet under the player | `EatDot` `$9224` after each step | `EatDot` | the cell, `ScoreAdd`, `DotsEaten`, `EatPause`, `BoardCleared`, `PelletMask`, `FrightenedTime`, ghost modes |
| collision player-ghost | hardware flags and positions in `GameStep` | `GameStep` `$887A-$8998` | eaten: `GhostMode` `$42`, `EatenCount`, score; else `DeathPhase` 1, `GhostFreeze` |
| second elapsed | pass counters | `UpdatePhase` `$985B` (schedule), the fright counter at `$8F76` | `ScheduleSecond`, `PhaseFlag`, ghost directions; `FrightenedTime` |
| 260 dots | `EatDot` | `GameStep` | `BoardCleared` -> `ClearPhase` 1-4 -> `LevelCount`, lives |
| death sequence end | `DeathAnimationStep` | `GameStep` | `RoundSetup` or game over (`TitleState` 3) |
| level setting | key `$0B` | key handler | `GameLevel` -> `LevelCount` at the game start |

## 2. Core algorithms (Stage 66)

### 2.1 Movement and speed (F-273)
- **Step (`StepObject` `$98E3`).** One step moves the object one pixel in its direction. The vertical axis moves on every step; the horizontal axis on **every second step** (the per-object toggle `StepToggle` flips at each horizontal step; a vertical step clears it), because horizontal pixels are twice as wide as scan lines. Ghosts do not move while `GhostFreeze` is set. Model equal to the ROM on 3,000 random cases.
- **Speed accumulator (`SpeedStep` `$99D6`).** The speed value `s` (a signed byte of `RoundParams`) selects a table value `t = T[|s|]`; `t` is added to the object's accumulator. **Without a carry the object takes one step. With a carry** the accumulator becomes `t` (not the remainder) and a **positive** speed gives **two steps** while a **negative** speed gives **none** (the object skips the pass). So the speed is `1 + 1/P` (positive) or `1 - 1/P` (negative) steps per pass, where the carry period is `P = floor(255 / t)`:
| Speed value | Table value | Carry every | Steps per pass |
|---|---|---|---|
| +0 | `$00` | never | 1.000 |
| +1 | `$11` | 15 passes | 1.067 |
| +2 | `$21` | 7 passes | 1.143 |
| +3 | `$31` | 5 passes | 1.200 |
| +4 | `$41` | 3 passes | 1.333 |
| +5 | `$51` | 3 passes | 1.333 |
| +6 | `$61` | 2 passes | 1.500 |
| +7 | `$71` | 2 passes | 1.500 |
| +8 | `$81` | 1 passes | 2.000 |
| -1 | `$11` | 15 passes | 0.933 |
| -2 | `$21` | 7 passes | 0.857 |
| -3 | `$31` | 5 passes | 0.800 |
| -4 | `$41` | 3 passes | 0.667 |
| -5 | `$51` | 3 passes | 0.667 |
| -6 | `$61` | 2 passes | 0.500 |
| -7 | `$71` | 2 passes | 0.500 |
| -8 | `$81` | 1 passes | 0.000 |
Model equal to the ROM on 3,000 random cases; the traced accumulator of ghost 0 rises by `$11` per pass (observed in Step 31's trace).
- **Which speed an object uses.** The player uses `RoundParams[5]` (normal) or `[6]` (while `FrightenedTime` is non-zero); a ghost uses `[0]` in the house (the row `$74` between X `$52` and `$A7`), `[1]` when frightened, otherwise `[2]`, `[3]` or `[4]` by the **speed stage** (`GhostSpeedStage` `$E2`) which `UpdateGhostStage` takes from the dots eaten against two thresholds per level (`$9954`, `$9963`): below the first threshold stage 2, below the second stage 3, beyond (or when the high byte of the count is non-zero) stage 4. The values per level class (`LevelClass` 0: board 0, 1: boards 1-3, 2: boards 4-20, 3: 21 and later), with the steps per pass in brackets:

| Parameter (`RoundParams`) | Class 0 (board 0) | Class 1 (boards 1-3) | Class 2 (boards 4-20) | Class 3 (21 and later) |
|---|---|---|---|---|
| 0: in the house | -7 (0.50) | -7 (0.50) | -6 (0.50) | -6 (0.50) |
| 1: frightened | -6 (0.50) | -5 (0.67) | -4 (0.67) | -7 (0.50) |
| 2: normal, stage 1 (few dots eaten) | -1 (0.93) | +1 (1.07) | +3 (1.20) | +3 (1.20) |
| 3: normal, stage 2 | +0 (1.00) | +2 (1.14) | +4 (1.33) | +4 (1.33) |
| 4: normal, stage 3 (most dots eaten) | +1 (1.07) | +3 (1.20) | +5 (1.33) | +5 (1.33) |
| 5: player, normal | +0 (1.00) | +2 (1.14) | +4 (1.33) | +2 (1.14) |
| 6: player, in fright | +2 (1.14) | +3 (1.20) | +3 (1.20) | +3 (1.20) |
(Steps per pass count vertical steps; a horizontal pixel takes two steps, section above.) At class 0 the player takes 1.00 steps per pass and a ghost 0.93, 1.00 and 1.07 in its three stages, so a ghost starts slightly slower than the player and ends faster; ghosts in the house move at half speed and frightened ghosts at 0.50-0.67; at the higher classes the player reaches 1.14-1.33 and the ghosts 1.07-1.33. Stage model equal to the ROM on 2,000 random cases (F-276).

### 2.2 Ghost steering (F-274)
At a junction (`JunctionDirections` non-zero) a ghost chooses its direction in `SteerGhost`: the open directions exclude **reversing** (table `$9852`); the ghost *wishes* the vertical side (up or down) and the horizontal side (left or right) of its target (`GhostTargetX/Y`, Step 27; a **frightened** ghost, mode bit 7, wishes the opposite sides, so it flees); it tries the axis with the **larger distance** first and then the other; if neither wished direction is open it takes the first open turn in the order up, down, left, right, or goes straight if there is none. Model equal to the ROM on 4,000 random cases. The targets themselves are the Step 27 model: chase (the player, ahead of the player, reflection, random when close) or the corners in scatter.

### 2.3 The scatter/chase schedule (F-275)
`UpdatePhase` runs once per play pass: `ScheduleTick` counts 60 passes, then `ScheduleSecond` is incremented. At the seconds below `PhaseFlag` is set (chase) or cleared (scatter) by level class; at each **chase** start the ghosts in mode 2 **reverse** their direction (table `$9E9B`). The counters run from the first play pass and are cleared with each round start.

| Class | Chase starts at (seconds) | Scatter starts at (seconds) |
|---|---|---|
| 0 | 7, 34, 59, 84 | 27, 54, 79 |
| 1 | 7, 34, 59 | 27, 54 |
| 2 | 5, 30, 55 | 25, 50 |
| 3 | 5, 30, 55 | 25, 50 |
Class 0 therefore is scatter 7 s, chase 20 s, scatter 7 s, chase 20 s, scatter 5 s, chase 20 s, scatter 5 s, chase for ever. Model equal to the ROM on 3,000 random cases; in the live game all 13 observed changes of `PhaseFlag` fall on these seconds (the first chase starts 418 passes after the first play pass).

### 2.4 Eating, scoring and the pellets (F-277)
- **Dot.** After each step `EatDot` acts only when the player is on a tile centre (`X` mod 4 = 2 and `Y` mod 8 = 4). The cell is row `Y/8 - 4`, column `X/4 - 11` of `ScreenBuf`; a cell value 1 is a dot: the cell is cleared, **10 points** are added (`ScoreAdd[4]` = 1, `AddScore`), `EatPause` is set to 1 (the player waits one pass: eating slows the player), the 16-bit dot count is incremented and at **260** `BoardCleared` is set. Model equal to the ROM on 3,000 cases.
- **Power pellet.** The four pellets are at (Y, X) = (`$3C`, `$3A`), (`$3C`, `$BE`), (`$A4`, `$3A`), (`$A4`, `$BE`), bits 0-3 of `PelletMask`. Eating one clears its bit, adds **50 points**, sets `EatPause` 3, sets `FrightenedTime` from the table (19 entries, in seconds by level; the first is 6) and `FrightenedTick` 60, resets `EatenCount` to `$FF`, and **frightens every ghost that is not already eaten** (bit 7 set; a ghost reverses unless its bit 2 is set). The fright lasts `FrightenedTime` seconds (decremented every 60 passes at `$8F76`). Model equal to the ROM on 2,000 cases; in the scripted run the time counted 6, 5, 4, 3, 2, 1, 0 with 95, 60, 59, 60, 60 passes between the steps.
- **Ghost eaten.** A frightened ghost that is hit becomes `$42` (eyes), `EatenCount` is incremented and the score is **200, 400, 800, 1,600** for the first to fourth ghost after one pellet (observed: 200). The eyes return (`$44`, `$04`) and the ghost is released again (`$02`).
- **Extra life** at 10,000 points (Step 27).

### 2.5 Collision (F-277)
For each ghost (not eaten) a **hit** is either the middle row (`$74`, the player and the ghost both on it) with a horizontal distance below 5 pixels, or **both** missile-player collision flags (`M1PL`, `M2PL`, the player's two inner missiles) set for that ghost's sprite with a vertical distance below 5 (the horizontal distance is not tested: the hardware overlap does that). A hit on a frightened ghost eats it; a hit on any other ghost starts the death sequence (`DeathPhase` 1, `GhostFreeze` 1, the sound silenced, a delay of `$60` passes). Model equal to the ROM on 2,500 random cases.

### 2.6 What the algorithms leave open
Ghost release (when each ghost leaves the house: `$9649`, observed at 80, 348 and later passes) and the return-home path of eaten ghosts are described by their observed transitions, not modelled; the level-complete score screens and the intermission animation are only characterised in Step 31.

## 3. Verification (T-202 to T-211)
- `states.py --check`: all 573 observed transitions are allowed, every write of a state variable has a static writer, the lives change by +-1 only, the machines are covered (46 of 98 listed transitions, the ghost lists include ghosts that were never eaten); `--mutations`: three detected.
- `gamealgo.py --check`: 12 properties (the documented tables equal the ROM; speed 3,000, step 3,000, steering 4,000, schedule 3,000 cases, 13 live phase changes, stage 2,000, collision 2,500, pellet 2,000, dot 3,000 cases, and the scripted pellet run); `--mutations`: seven detected (the model reads the ROM's tables, so table changes are caught by the documented values; code changes by the models).
- Problems found on the way and fixed: the collision model first required the middle row for a hit there (the ROM also accepts the flag test on that row: 9 of 2,500 cases differed); the two first mutation tests of table bytes were equivalent for a model that reads the same table and were replaced by a check against the documented values; the first pellet poke stopped the player, so nothing was eaten (the rules loop does not call the eating routine for a stopped player): the poke now sets the direction and the toggle.
- With the scripted pellet run **all 107 functions have executed** in the union of the runs (the six that never ran in Step 31 are the pellet, ghost-eating and frightened-ghost routines).

## 4. Limits
1. Ghost release timing and the eaten ghosts' way home are observed but not modelled; fruit does not appear in any run (settled at Step 68: it does appear, F-476).
2. The pellet and ghost-eating run is a **scripted poke** (positions), one pellet, one ghost, level 0; levels with other speed classes were exercised only in the simulator and by the tables.
3. The models read the ROM's tables; a wrong table value would pass the model and is caught only by the documented values, which come from the same ROM.
