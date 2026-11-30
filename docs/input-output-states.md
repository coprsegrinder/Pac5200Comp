# Input and output, state transitions and the firmware interface (Stages 57-59)

Tools: `tools/io_check.py` (comparison with the static findings: `--check`, `--mutations`), `tools/dynamic.py` (new scenarios `probe`, `ioscn`, `keys`, `life`, `fw` and the controller injection `stick()`), `tools/runtime_check.py` (Step 29, re-run). Run results are derived material and stay local in `analysis/step29/` (ADR-0001). The firmware (`5200.rom`) is only read locally; this document describes its behaviour and does not reproduce it.

## 0. Method and a trap in the method (F-222, F-223)
- **Controller input.** The firmware copies the eight pot readings into `PADDL0-7` (`$11-$18`) once per frame, before the game's vertical-blank handler. The debugger overwrites the two bytes of port 1 (`$11/$12`) at every `$85D1` entry for the frames of a window, so the game's main loop reads the injected value. The centre is `$72` (114), the game decodes with `$A0` and `$40`.
- **Keys.** As in Step 29 (the key handler `$85E5` is called with the translated key); the presses are now counted with the debugger temporary `@t0` (in hexadecimal: `r` takes numbers as hexadecimal, so `@t0 10` was 16 and the eleventh press never fired: found and fixed).
- **The trap (F-223).** A run with key injection and **no memory-access tracepoint** starts the game half-initialised: START is accepted (`TitleState` 0, key code `$0C` stored) but the new-game initialisation `$8DBB` never runs (no lives, `KeyEvents` stays 1, `VblCount` 0); with **any** write watch (`bta`) the same injection gives the complete start (lives 3 at frame 703). A code tracepoint that never fires (`bt` at an unused address) does not help. The result is deterministic (three runs each: plain 0/0, watch 2/3, dummy 0/0). The cause lies in Altirra's CPU core handling of the debugger's PC change; the complete start is the correct game behaviour (it matches the static code, the on-screen lives, and the whole game flow below). Consequently every scenario with injection now adds a reference write watch (`REFWATCH`, the frame-pacing flag `$4A`), and the Step 29 runs that had been made without it were repeated (F-224; the hypothesis F-221 "`PlayerLives` stays 0" is **disproven**, it came from this artefact).

## 1. Input observation (Stage 57, F-225 to F-227)
| Input | Observation | Verification |
|---|---|---|
| Stick | the decode `$7000` (called from `$8A18` every main-loop pass while the player moves) sets `$EC/$ED` (X axis: `$EC`=`$FF` for pot0 >= `$A0`, `$ED`=`$FF` for pot0 < `$40`) and `$EB/$EA` (Y axis: `$EB`=`$FF` for pot1 >= `$A0`, `$EA`=`$FF` for pot1 < `$40`) and the direction bits in `$EF` (`$C0` for the high, `$30` for the low side); centre sets none | 523 calls (487 inside the left, right and up windows; the down window has none because the player stood at a wall): every call equals the model whose thresholds are read from the ROM bytes |
| Player movement | left: `ActorX[4]` (`$6C`) decreases by one pixel (store `$990F`), right: increases (`$991E`), up: `ActorY[4]` (`$67`) decreases (`$98F5`); one pixel about every 2.1 frames (about 28 pixels per second); the player stops at a wall and the decode is then not called (87 calls in the 200-frame up window) | steps of exactly one pixel in all windows |
| Initial motion | with no input the player starts moving left by itself at frame 964, 264 frames after START (after the start jingle) | `life` and `probe` runs |
| Keys on the title screen | `$0A` toggles `TwoPlayerFlag`; `$0B` steps `GameLevel` 1, 2, 4, 6, 8, 10, 12, 0 (the handler adds 1 and a second 1 when the new value is odd and at least 3, and wraps at 13) | observed sequence equals the model from the handler's code; level 12 is the largest menu value (confirms the Step 27 hypothesis) |
| Keys in the game | `$0D` toggles `PauseFlag` (`$00`/`$FF`; only when `TitleState` is 0); no object moves while it is `$FF` (468 position writes before the pause, 0 during); `$0E` (reset) restarts the start-up (`TitleState` 1 at the next frame, 2 six frames later) | `keys` run |
| START | `$0C`: `TitleState` 0 (store `$860C`), `$849B` clears the game block `$28-$47`, lives are set to 3 (`$8E09`, `$8E0B`) at frame 703, the key code is consumed at `$8DC0` | `keys` and `life` runs |
Not observed: fire buttons (`TRIG0-3`, `CONSOL`), the second controller, real keyboard decoding (the firmware's key translation): the scripted runs do not exercise the firmware keyboard interrupt. A single earlier run with real window keystrokes showed the key handler being entered about eight times per frame while a key is held, with raw `KBCODE` values `$1F/$1D/$1B/$05/$19/$09` (low bits), but the translation and the key mapping were not verified (Not verified, Stage 63).

## 2. Output observation (Stage 57, F-228 to F-231)
- **Score.** 29 `AddScore` calls during the left/right/up windows add 290 points (ScoreAdd summed at each call); the score line `$202A-$202F` shows `$12 $19 $10` = "290". Each dot is 10 points (29 dots).
- **Sprites.** `HPOSP0-3` (`$C000-$C003`, written together by `$9762`) follow `ActorX[0-3]` (the four ghosts) within two frames, and the four missiles `HPOSM3..HPOSM0` (`$C007-$C004`, `$91F0`-`$91FF`) follow `ActorX[4]` at +0, +2, +4, +6: **the player (Pac-Man) is drawn with the four missiles side by side, the ghosts with the four players** (F-229; this settles the Step 26 question which hardware serves which object). 4,936 of 4,940 position writes agree; the other four are one frame in which all four ghost positions are 0 (hidden) while the player dies.
- **Sound.** 2,188 audio-register writes in 2,000 frames come from 16 store instructions of six routines, all static stores covering the register: `$8665` (silence at start-up), `$87D3` (the start jingle on `AUDF1/AUDC1` and `AUDF2/AUDC2`, frames 707-959), `$8F5F` (`AUDF2/AUDC2` during play, 616 frames), `$90C8`/`$90EE` (`AUDF1/AUDC1`, 167 frames) and `$8E56` (`AUDF1/AUDC1`, frames 1,583-1,711, coinciding with the hidden ghosts: Hypothesis, the death sound); the roles of the first two (movement and dot-eating sounds) are inferred from timing only (Hypothesis), `SilenceSound` `$90F2`. **`SoundSequencerStep` `$73E3` never runs** in these scenarios (title, jingle, play, death, game over): its sound table is used for something not yet reached (Hypothesis: the intermission or a bonus event).
- **Display registers.** The shadows `SDMCTL` `$07` and `SDLST` `$05/$06` equal the hardware `DMACTL` and `DLIST` (`$3E`, `$9F01` at frame 2,001). The colour shadows differ from the hardware at a frame boundary because the display-list handlers change colours down the screen.

## 3. State transitions (Stage 58, F-232 to F-235)
A 4,500-frame run with START at frame 700 and no other input gives this timeline (writes to `$21-$FF` logged; each row is an observed change with the writing instruction):
| Frame | Event | Evidence |
|---|---|---|
| 2 | firmware reset clears RAM | store `$FD3D` |
| 261 | game start-up: `TitleState` = 1 (store `$8411`); the game's clear loop `$840C` | |
| 267 | title menu ready: `TitleState` = 2 (store `$8757`) | |
| 700 | START: `TitleState` = 0 (`$860C`); `$849B` clears the game block | |
| 703 | new game: `PlayerLives[0..1]` = 3 (`$8E09/$8E0B`), ghost 0 mode = 2 (`$8DF2`), `$57`=`$F9`, `$3A`=15 | |
| 707-959 | start jingle (`$87D3`) | audio |
| 868 | round start: `PlayerLives[0]` 3 -> 2 (`DEC` at `$8D34`) | |
| 964 | the player starts moving (left) | |
| 1,044 / 1,312 | ghost 1 / ghost 2 leave the box (`GhostMode` 2) | |
| 1,382 | ghost phase flag `$E7` = 1 (store `$989B`) | |
| ~1,560-1,711 | the player is caught: death sound `$8E56`, ghosts hidden for a frame | |
| 1,819 | next round: lives 2 -> 1, `GhostMode` 0 then 2 and `$E7` 0 (by `$8DC0/$8DF2`), objects back at their start positions | |
| 2,935 | next round: lives 1 -> 0 | |
| 4,050 | game over: `$28` = 1 (`$8B17`), `TitleState` = 3 (`$8B1B`) | |
| 4,307 | `TitleState` = 4 (`$8757`, the same store as the title's 2) | |
Rules confirmed (F-233): `PlayerLives` is set to 3 at the game start and **decremented at every round start, so it counts the lives left after the current one** (the game over comes after the round that starts with 0); this replaces the Step 29 hypothesis F-221. After a death the ghost modes and `$E7` are reset in the frame of the decrement, the objects return to the start positions `ActorY` = `$64,$74,$74,$74,$A4`, `ActorX` = `$7C,$7C,$70,$88,$7C` (confirmed at the start of all three rounds); in every round ghost 1 leaves before ghost 2: 324 and 608 frames after the round start in rounds 2 and 3, and at frames 1,044 and 1,312 in round 1 (176 and 444 frames after the decrement at 868). `TitleState` takes the values 0 (game), 1 (start-up), 2 (title), 3 and 4 (after game over). The pause flag and the reset key are described in section 1.

## 4. The firmware interface (Stage 59, F-236 to F-239)
Observed in a run from reset to frame 900 (START at 700), with the firmware's entries traced:
| Service | Observation |
|---|---|
| Reset (`$FD23`) | once, at frame 2; zero-page clear (store `$FD3D`); the banner and the 255-frame wait; hands over at frame 260/261 |
| NMI (`$FCA2`) | 4,121 entries in 900 frames: 895 vertical blanks and about 3,200 display-list interrupts (3.6 per frame) |
| Vertical-blank service (`$FCB8`) | once per frame: increments `RTCLOK` (`$01/$02`), counts `ATRACT` (`$04`) (the main loop zeroes it each pass), **reads all eight pots into `$11-$18` once per frame with one store (`$FCF7`)**, then calls the game's deferred handler `$85D1` through `VVBLKD` |
| Default display-list handler (`$FEA1`) | 254 runs, all during the banner (before the game installs `VDSLST`) |
| Boot banner | during frames 10-260 the firmware also cycles the player-0 colour shadow `PCOLR0` (502 writes); after the hand-over it writes no game shadow |
| What the firmware writes after the hand-over | only `$01`, `$02`, `$04`, `$11-$18` and the stack: no game variable, no vector (the vectors `$0204-$020B` are written by the cartridge only) |
| Calls from the cartridge | none: no `JSR` from the cartridge reaches `$C000` or above (static), and all 257 firmware instructions executed in the run lie in the code statically reachable from the reset, NMI, IRQ and default-vector entries (341 instructions) |
| Hardware writes by shadow copy | `DMACTL` and `DLIST` equal their shadows; the colour registers are changed by the display-list handlers |
The interface a port must provide is therefore small: a frame tick (RTCLOK), the pot-to-`PADDL` copy (and the key code in A for the keyboard continuation), the shadow-to-hardware copy of DMACTL, DLIST and the colour shadows, the call of the deferred vertical-blank handler (unless `CRITIC` is set) and the display-list interrupt dispatch.

## 5. Verification (T-162 to T-171)
`tools/io_check.py --check` (27 properties: 5 input, 5 output, 5 keys, 5 states, 7 firmware) and `--mutations` (5 mutations, each detected by the intended property; the first mutation of the stick threshold, `$A0` to `$B0`, was an equivalent mutant for the injected values and was replaced by `$D0`). Step 29 (`runtime_check.py`, `breakpoints.py`) and Step 28 (`dynamic_check.py`) checks still pass on re-run data.

## 6. Limits
1. Single scenarios: no fire button, no second player, no eating of ghosts or fruit (no power pellet eaten), no level change during play; many of the 21 unreached functions remain.
2. The firmware keyboard path and key translation are not exercised (injected keys); the real-keystroke observation is unverified.
3. The Altirra artefact of section 0 means every injection run must carry an access watch; results without one are not valid.
4. Altirra 4.40 evidence only.
