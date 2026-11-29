# Calling conventions and the function relationship map (Stages 39 and 40)

Tool: `python -I tools/relations.py` (report, `relations.csv` local) and `python -I tools/relations.py --check` (15 invariants). Builds on `docs/calling.md` (parameters and return values), `docs/functions-and-loops.md` and `docs/control-flow.md`. Static analysis of the reached code plus runs of the ROM's own routines in the 6502 simulator (`tools/sim6502.py`). Addresses are program addresses (ADR-0004).
**This step completes Phase IV (control flow and function reconstruction).**

## 1. Calling conventions as observed (Stage 39)
There is **no single calling convention**: the code is hand-written assembly with conventions that hold per routine group. What can be stated as rules (F-142, F-144 to F-146):
| Topic | Observed rule |
|---|---|
| Argument registers | X most often selects a record or index (24 functions need X only); A carries a value (4 need A only), Y an offset (4). 63 of 107 functions need no register. Only 23 of 135 call sites load an immediate right before the call; most arguments are prepared earlier or live in zero page |
| Results | mostly through memory (37 functions write hardware, many write variables). Results in registers: X (20 functions), A (4), A+X, A+Y, flags N or Z (3). **The carry flag is never used as a result** and **no function expects a flag from its caller** |
| Register preservation | not systematic: 57 functions change all of A, X and Y; 15 preserve all three; callers do not rely on a callee-saves rule |
| Stack | no `PHP/PLP`, no `TSX`; `PHA/PLA` only to save registers in the display-list handlers (`$751C` two registers, `$854F` and `$85A2` A, X and Y) and in two small functions (`$935C`, `$93CF`: one pair each); two `TXS` (`$84A0` in the restart path and `$8513` in every main-loop pass) set the stack pointer to `$FF` |
| Stack depth | worst case below each root: start-up chain 11 bytes, keyboard handler 11, display-list handlers 2-3, vertical-blank handler 0. With a keyboard IRQ (3 bytes by hardware + 3 pushed by the firmware) and two nested NMIs (3 bytes + handler pushes each): **at most 40 of the 256 bytes** |
| Interrupt flag | `SEI` only in start-up and the restart entry (`$8386`, `$8391`); `CLI` after start-up (`$83D3`) and in the keyboard handler (`$860E`) right before it jumps to the restart point (the interrupt is abandoned, never returned from by `RTI`, so the handler must clear the flag itself, F-133) |
| Decimal mode | `SED` at `$9360` and `CLD` at `$93A1` in one function (`$935C`, which also saves A): decimal arithmetic is confined to that routine (a score or BCD addition); `CLD` also at `$8397` in start-up |
| Handlers | display-list handlers push and pull the registers themselves and end in `InterruptExit` (`$85CB`); the vertical-blank handler and the keyboard handler rely on the firmware having pushed A, X and Y and also leave through `InterruptExit` |
| Zero-page pointers | `(zp),Y` is used with `$40`, `$42`, `$44` (`InPtr`), `$46` (`OutPtr`), `$4C` and `$5E`; `$44-$47` are reused as scratch pointers by several routines |
| Zero-page variables | 144 variables used directly (refined in Step 24, `docs/variables.md`: most single-function variables are state, only 10 bytes are scratch); 67 are touched by a single function; `$0033` (16 functions), `$0044/$0045` (11), `$00DE` (11), `$0046/$0047` (9) and `$0032` (8) are the most shared |
The conventions are descriptive. A reimplementation must reproduce the original **behaviour** (including which state each routine changes), not copy the conventions.

## 2. The frame schedule (Stage 40)
- **Every frame:** the firmware's vertical-blank routine runs first (frame counter, shadow-register copies, controller reads, F-063), then `VBlankHandler` clears `FrameWait` and `DliStep`, selects the firmware font and counts frames in `VblCount`. Display-list interrupts then fire at the flagged lines: **4 per frame on the title/menu display list** (handler `$854F`: step 0 selects font `$30` and two colours, steps 1 and 2 set colours, step 3 clears colour registers), **5 on the game display list** (handler `$85A2`: step 0 selects font `$18` and colours, steps 1-4 take their fonts from `ChBaseTable`, which has exactly 5 entries) and 1 on the RAM display list (handler `$751C`). The match between interrupt lines and handler steps is checked (T-100) and turns F-106 (the extent of `ChBaseTable`) into a confirmed fact.
- **Main loop (`MainLoop`, `$850B`):** waits until `FrameWait` is clear, re-arms it, sets the stack pointer, then runs one pass: if the pause variable `$79` is non-zero it calls `SilenceSound` and repeats; otherwise `$8B23` for the two objects `X=$2A` and `X=$47`, then (if `$21` is non-zero, the title/menu state) `$8719`, else the game logic `$87D3` followed by `$8B45` when `$C3` is zero. A pass shorter than a frame waits at the top; a longer one is cut by the next vertical blank clearing the flag.
- **Initialisation phase** (`Start` and `$8391`): 12 calls: the blank display list (`SetDisplayListBlank`), the two decoder runs (`DecoderB` for streams 1 and 3, plus the inline decoder A) with their four primitives.
- **Entry to the main phase** (`$8497`, 14 calls): `SilenceSound`, then **`CopyMasterToScreen`, `SaveScreenToBackupA`, `SaveScreenToBackupB`** (`$9122`, `$9140`, `$915E`: each copies 1 KB, confirmed by running them in the simulator, F-143), then screen set-up `$8DBB`, `$8E07`, and `$86B2` or `$8696` depending on the two-player flag `$22`.
- **Keyboard (asynchronous):** see section 4.

## 3. Subsystems and ownership (F-147 to F-149)
- **Call cones of the top-level routines of the main phase.** `$87D3` (game logic) reaches 82 functions, 62 of them private to it, and touches the random number generator, sound and video; `$8719` (title/menu logic) reaches 16 (3 private; sound, video); `$86B2` reaches 12, `$8E07` 9 (sound), `$8DBB` 6 (video), `$8696` 5; `$8B45` and `$8B23` are small and private. So the program is essentially two large cones (game, menu) over a set of shared helpers.
- **Hardware ownership:** **sound** is written by 14 functions (`$73E3`, `$8665`, `$87D3`, `$8BB9`, `$8BEC`, `$8E56`, `$8F5F`, `$8FEA`, `$903B`, `$903F`, `$905C`, `$90C8`, `$90EE`, `SilenceSound`); **video registers** by 18 functions; the scan-line synchronisation `WSYNC` by 2 (the display-list handlers); the **random number generator** is read by exactly one function (`$9A06`, in the `$9A06` function group), so all randomness of the game comes from there.
- **Interrupt interface** (variables used both by interrupt handlers and by the main flow, F-148):
| Variable | Written by handlers | Main flow |
|---|---|---|
| `FrameWait` `$4A` | `VBlankHandler` clears it | `MainLoop` and the screen set-up (`$7200`) set it and wait |
| `$21` | keyboard handler (START clears it) | written by `$8391`, `$8719`, `$8A33`; read by `$8497`, `$8719` |
| `$22` | keyboard handler (key `$0A` toggles) | read by `$8497`, `$8719`, `$87D3`, `$8A33` |
| `$23` | keyboard handler (key `$0B` steps it) | read by `$8497`, `$8719`, `$8E07` |
| `$79` | keyboard handler (PAUSE toggles) | read by `$8497` (`MainLoop`) |
| `KeyCode` `$F1`, `KeyEvents` `$F3` | keyboard handler | consumed by `$9786` (probably the decoder of the secret key sequence that shows the credit, F-051; not yet analysed) |
| `DliColour1/2` `$53/$54`, `$7E`, `$04C0` | (read by the display-list handlers) | written by screen set-up and `$8CB1`, `$7200` |
- **No function is shared** between the main flow and the keyboard handler's own code; data is the only coupling.

## 4. The keyboard and menu state machine (F-150 to F-153)
The ROM's own keyboard handler (`$85E5`) was run in the simulator for every key code in each state (T-099). All behaviour below is the code's, independent of the hardware:
- **Debounce:** a key is ignored unless at least 10 frames have passed since the previous one (`VblCount`); an accepted key stores its code in `KeyCode` and counts in `KeyEvents`.
- **State variable `$21`:** `0` = playing; non-zero = title/menu. The two menu keys act only when `$21` is **even and non-zero** (menu ready); with `$21 = 1` (title still starting up) they are ignored.
- **Key `$0A` ("1-2 player"):** toggles the player flag `$22` (0 and 1) in the menu. **Key `$0B` ("game level"):** steps `$23` through 1, 2, 4, 6, 8, 10, 12, 0 and repeats (eight settings). **Key `$0C` (START):** clears `$21`, enables interrupts and jumps to the restart point `$8497` (also restarts while playing). **Key `$0D` (PAUSE):** toggles `$79` between zero and non-zero, only while playing. **Key `$0E` (RESET):** jumps to the full restart `$8391` in every state. Other keys only record themselves (`$9786` reads them).
- The key labels follow the on-screen messages ("PRESS 1-2 PLAYER FOR 2 PLAYER GAME", "PRESS GAME LEVEL TO CHANGE DIFFICULTY", "PRESS START TO PLAY GAME") that the code shows. That the firmware's key-code translation maps the physical keypad, Pause and Reset keys to `$0A`-`$0E` in this way is a hypothesis to be checked against the emulator (Stage 63).

## 5. Verification (T-099 to T-108)
- **Keyboard behaviour:** 8 properties hold (T-099); four **mutations of the ROM** (changed `CMP`, removed debounce, `ROR A` replaced by `NOP`, `INC $23` redirected) each make the checks fail (T-101), so the checks do detect behavioural changes.
- **Invariants** (`--check`, 15): the keyboard properties, stack use below 64 bytes, finite stack need for every function (no recursion), no shared function between main flow and keyboard handler, 5 interrupt lines = 5 `ChBaseTable` entries, 4 title interrupt lines, every interface variable used on both sides, the pipeline contains the expected calls (T-100).
- **Functions confirmed by running them:** `CopyMasterToScreen`, `SaveScreenToBackupA`, `SaveScreenToBackupB` copy exactly 1 KB with no other RAM writes (2,562 simulated instructions each); `SilenceSound` writes zero to the eight audio registers (code reading) (T-102). The decoders run in the simulator reproduce the three streams (Step 22).
- The bit-exact gate passes with the five new names (T-104).

## 6. Limits and open questions
1. Stack figures are worst-case static bounds (every `PHA` counted); dynamic confirmation needs a run (Phase VI).
2. The meaning of `$21`'s other values, `$C3`, `$28` and the called routines of the main pass is for Phases V-VII; the relationship map shows structure, not game semantics.
3. Frame timing (how long a pass takes) is not measured; it needs cycle counts (Phase VI).
4. Key labels and the firmware's key-code table remain hypotheses until compared with the emulator.
