# Variables and register usage (Stages 41, 42 and 43)

Tool: `python -I tools/variables.py` (report; writes `variables.csv` and `registers.csv` locally), `--check` (invariants), `--show ADDR` (one variable), `--doc` (the tables in the appendix). Builds on `docs/calling.md` (liveness and parameters), `docs/conventions-and-relations.md` (interrupt interface) and `docs/memory-map.md` (RAM areas). Static analysis of the reached code plus runs in the 6502 simulator. Addresses are program addresses (ADR-0004). **All role labels are inferred from behaviour (stored constants, comparisons, increments, indexing, hardware stores); they are Hypotheses until the code that uses them is read.** Only seven names were added to the source this step, each backed by code reading (section 5).

## 1. Method
- **Variable** = a RAM address accessed by direct address (zero page or absolute) outside the large buffers (screens, fonts, backups, sprite pages). 191 variables: 164 in zero page, 27 elsewhere (console vectors, `$04C0/$04C1`, display-list bytes the code patches, a few bytes of the score line).
- **Patterns** per variable: constants stored, constants compared with, `INC/DEC`, `LDA/EOR/STA` read-modify-write, loads into X/Y, use as a pointer, copies from/to other variables, hardware stores and reads, the functions that read and write it, and whether the writer runs in interrupt context.
- **Lifetime** from the whole-program liveness of `tools/calling.py`: a variable is *live at the top of the main loop* (`$850B`) if its value can be read in the next pass before being rewritten; *needed at a function entry* if some function reads it before writing it.
- **Interrupt context** = the call cones of the keyboard handler, the three display-list handlers and the vertical-blank handler; **main flow** = the rest of the program reachable from `Start`.
- **Classes**: `C` console variable (`$00-$18`, RAM vectors); `G1` persistent state (live at the top of the main loop, or shared with / read by an interrupt handler); `G2` communication (value enters a function at its entry but is not kept between passes); `L1/L2` scratch (private to one function / reused by several: defined before use in every function, never needed at an entry); `T` table (the address is also the base of indexed accesses: an array whose elements are not separate variables, Stage 47); `W` write-only and `R` read-only in the reached code.

## 2. Global variables (Stage 41; F-156 to F-161)
| Class | Count | Meaning |
|---|---|---|
| `G1` persistent state | 92 | 89 are live at the top of the main loop; 9 are written or read by interrupt handlers |
| `G2` communication | 1 | `$E4` (written by four functions; its value enters `$99E2`) |
| `T` table (zero-page arrays) | 34 | bases `$28`, `$34`-`$3E`, `$48`, `$4E`, `$53` (`DliColour2`), `$57`, `$5E`, `$63`, `$68`, `$6D`, `$72`, `$8E`, `$A0`, `$A4`, `$A8`, `$A9`, `$AC`, `$B4`, `$B8` and bytes in `$0400-$04FF`, `DlRam`, `ScoreLine` |
| `W` write-only | 26 | written in reached code, never read there (read by hardware/firmware, or by code not reached; e.g. `$58-$5D`, `$A1-$A7`) |
| `R` read-only | 11 | read, never written directly (`DliColour1` `$54`, `$55`, `$56`, `$65-$67`, `$6A-$6C`, two bytes of `ScoreLine`): they lie inside the range of an indexed store and are probably written through arrays |
| `C` console | 17 | the firmware's shadow registers and vectors that the game uses |
| `L1/L2` scratch | 10 / 0 | see section 3 |

- **Initial state (F-156, Confirmed).** The loop `LDX #$20 / LDA #0 / STA $00,X / INX / BNE` at `$8408-$840F` clears **zero page `$20-$FF`** (224 bytes) on every start **and every restart** (RESET enters at `$8391`, before the loop). The simulator confirms that it writes zero to exactly `$0020-$00FF`, and no game zero-page variable is read earlier on the start-up path. So **every game zero-page variable starts at 0** unless start-up code sets it, and a reimplementation must clear them at the same moment. Not cleared by it: the console variables `$00-$1F` (the firmware's), `$04C0`, `$04C1`, `$202B` and `$2048` (their initial value is an open point, section 7). Start-up also clears `$2039-$203E` (six bytes of the score-line area) and the RAM character sets `$1800-$1BFF` and `$3000-$33FF`, and copies the text "HIGH SCORE" to `$200F`.
- **Interrupt interface (F-157, Confirmed).** Interrupt handlers write nine variables: `DliStep` `$20`, `TitleState` `$21`, `TwoPlayerFlag` `$22`, `GameLevel` `$23`, `FrameWait` `$4A`, `VblCount` `$4B`, `PauseFlag` `$79`, `KeyCode` `$F1`, `KeyEvents` `$F3`. The handlers read `DliColour1/2` (`$53/$54`), `$55`, `$56`, `$7E` and some of the shared state; the main flow writes `DliColour2`, `$7E` and `$04C0`. This agrees with the interface of Step 23 (checked by `--check`).
- **Most widely shared variables:** `CurrentPlayer` `$33` (16 functions), `InPtr` and `PassCounter` `$DE` (11 each), `OutPtr` (9), `DecodeTemp` (8), `TitleState` and `TwoPlayerFlag` (5 each). 92 of the 191 variables are touched by one function only; of those only 10 are scratch (section 3); the others are state kept between passes (for example countdown timers set and tested in one routine).
- **Roles of the 92 persistent variables** (a variable can have several): counters that only count up 29, loop-index sources (loaded into X or Y) 18, flags (two or three constant values, tested with a branch) 17, **timers** (decremented, tested, reloaded from a constant: `$26`, `$2D`, `$30`, `$31`, `$7B`, `$7C`, `$80`, `$87`, `$C4`, `$CA`, `$CC`, `$CF`, `$D9`, `$DF`, `$E8`) 15, pointers 8 (four advanced with `INC`), count-down 4, hardware shadows 3, toggles 2 (`$22` by `EOR #$01`, `$79` by `EOR #$FF`), state/mode 2.
- **Lifetimes (Step 25, F-171).** Block clears at three moments give nested lifetimes: zero page `$20-$FF` is cleared at program start and restart, `$28-$47` at the start of each game and `$5E-$FF` at the start of each screen (`docs/stack-and-memory.md`).
- **Zero-page pointers (6):** `$40`, `$42`, `InPtr` `$44`, `OutPtr` `$46`, `$4C`, `$5E` (the data pointer of `$9224`; `$8DBB` also writes `$5E,X` as an array).
- **Per-player tables (Hypothesis, for Stages 47-48).** `$8E07` stores 3 into `$34` and `$35` and `GameLevel` into `$38` and `$39`; with `CurrentPlayer` (0 or 1) as the index in 20 places, `$34/$35` look like per-player lives and `$38/$39` per-player level. Not named yet (see `docs/arrays-and-structures.md`: they are two-element per-player arrays).

## 3. Local variables (Stage 42; F-162, F-163)
- **Only 10 variables are scratch** (class `L1`, none `L2`): `$4C`, `$4D` (a pointer built and used inside `$8B54`), `$5F` (high byte of the `$5E` pointer in `$9224`), `$78` (in the decimal routine `$935C`), `$DC`, `$DD` (in `$8B54`), `$EA-$ED` (four bytes in the routine `$7000`). Each is defined before it is read in every function that uses it and is never needed at a function entry. They belong to four functions.
- **Refinement of F-145.** F-145 counted 67 zero-page variables touched by one function as "scratch candidates". The liveness test shows that most of them are not scratch but state: written or tested in one routine and kept from one pass to the next. The widely shared bytes `$33` and `$DE` are persistent state, not scratch.
- **No stack locals.** The only pushes are register saves (`PHA`) in `$751C`, `$854F`, `$85A2`, `$935C`, `$93CF`; no routine builds a stack frame and nothing reads the stack with `TSX`. Temporary values live in the registers A, X and Y (section 4) and in these ten zero-page bytes.
- **Dynamic confirmation (T-110).** Each function that uses a scratch variable was run in the simulator with that variable flipped (9 random trials in three RAM styles): its registers and its writes outside the scratch variables never changed (5 functions ran to completion, all 10 variables were flipped). The mutation tests (T-112) show that the test notices some, not all, broken definitions.

## 4. Register usage (Stage 43; F-164, F-165)
| | A | X | Y |
|---|---|---|---|
| Loads (immediate / memory) | 326 / 431 | 76 / 42 | 65 / 12 |
| Stores | 558 | 25 | 30 |
| Compares | 187 (`CMP`) | 38 (`CPX`) | 14 (`CPY`) |
| Arithmetic / logic / shifts | 85 / 73 / 60 | - | - |
| Steps (`INX/DEX`, `INY/DEY`); of which directly followed by a branch | - | 81; 50 | 40; 20 |
| Indexed addressing | - | 344: `zp,X` 187, `abs,X` 157 | 101: `abs,Y` 59, `(zp),Y` 42 |
| Transfers from / to | 52 / 30 | 17 / 26 | 13 / 26 |
| Stack | 20 (`PHA/PLA`) | `TXS` 2 | - |
- **X is the index and loop register.** It selects the element of the parallel zero-page tables (an object or a player), indexes the screen buffers and counts loops: 36 functions use it as a loop counter, 64 as an index, 35 need it as a parameter and 22 return a result in it. Loops count down: 41 closed by `DEX` against 8 by `INX`; 9 end with `CPX`.
- **Y is the pointer offset.** 16 functions use `(zp),Y` (the decoders, the screen routines); 15 use Y as a loop counter (`DEY` 19 loops, `INY` 1, `CPY` 6); 36 functions never touch Y.
- **A is the accumulator and data path.** 28 functions do arithmetic, 27 logic, 17 shifts, 45 compare; 34 only move data. A is saved on the stack in 6 functions.
- **Multi-byte arithmetic.** 16 `ADC` without a `CLC` and 9 `SBC` without a `SEC` within three instructions: carry chains of 16-bit values. The decimal routine `$935C` is the only user of decimal mode.
- **Registers carried across calls:** of 135 call sites, X is live after the call and preserved by the callee in 36, Y in 13, A in 8. Callers therefore do rely on callees leaving X (and sometimes Y) alone, but the guarantee is per callee, in line with F-142 (no global convention); 49 functions preserve at least one register, confirmed by running them (T-111).
- Per-function role strings (`$XXXX,A,X,Y`) are in the local `registers.csv`.

## 5. Names added to the source (F-158, F-159)
Seven zero-page variables, each backed by code reading and, for the menu variables, by running the ROM's own handler (Step 23). The behaviour is Confirmed; the meaning of the labels is a Hypothesis.
| Name | Address | Evidence |
|---|---|---|
| `TitleState` | `$21` | 0 playing; `INC $21` at `$8411` right after the clear loop gives 1; the menu advances it to 2; START clears it (F-150, F-152) |
| `TwoPlayerFlag` | `$22` | toggled `EOR #$01` only by key `$0A`; read by `$8497` (selects `$86B2` or `$8696`), `$8719`, `$87D3`, `$8A33` (`LDA $22 / BEQ`: the one-player path skips the player switch) |
| `GameLevel` | `$23` | stepped 1,2,4,6,8,10,12,0 by key `$0B`; copied to `$38/$39` at `$84AE` and `$8E0D`; read by `$879C` |
| `PauseFlag` | `$79` | toggled `EOR #$FF` by key `$0D` while playing; the main loop does `LDA $79 / BEQ ... JSR SilenceSound / JMP MainLoop` |
| `CurrentPlayer` | `$33` | `$8A33`: set to 0 right after restoring ScreenBuf from `BackupA` and to 1 after `BackupB`; 20 `LDX $33` use it as the index of per-player tables. Strong hypothesis; it also refines F-073: the two backups are probably the two players' playfields |
| `PlayerSwitchDelay` | `$2D` | loaded with `$30` when a player switch starts; `$8A33` decrements it once per call and acts when it is 0 |
| `PassCounter` | `$DE` | `INC $DE` once per main-loop pass (`$8536`); the sound sequencer `$73E3` also counts it (`$740E`) and restarts it at `$FF` after every 4th tick; game routines test it with `AND #$03`, `#$07`, `#$0F` for periodic actions |
The key labels (1-2 player, level, pause) remain a hypothesis (F-153). `DliColour1/2`, `FrameWait`, `VblCount`, `KeyCode`, `KeyEvents`, `DliStep`, `InPtr` and `OutPtr` were named earlier and agree with the classifier (T-107).

## 6. Verification (T-107 to T-116)
- **Classifier against known facts (T-107):** the roles established in earlier steps are reproduced: `FrameWait` is a flag shared with the interrupt handler; `VblCount`, `KeyEvents` and `DliStep` are counters; `InPtr`/`OutPtr` are pointers; `DliColour1/2` are hardware shadows; `KeyCode` is written by the handler and read by the main flow; `$21-$23` and `$79` are persistent; console shadows are console variables.
- **Invariants** (`--check`, 25): the classes partition the 162 variables the code addresses directly (each classified once); agreement with the Step 23 interrupt interface; every pointer has an accessed high byte; scratch variables are never live at the top of the main loop; register accounting equals the instruction counts (loads, stores, transfers, steps, compares); no game variable is read before the clear loop; the simulator run of the clear loop; the flip test; the preserved-register test; four mutation tests.
- **Mutation tests (T-112):** removing the defining store of a scratch variable is detected in 2 of 9 mutations (the others change no output in the trial runs: equivalent or untested paths); making a function that preserves Y change it is detected in 7 of 12; removing `INC $4B` or the `EOR #$FF` of `$79` changes the inferred role.
- **Corrected during the work (T-113):** a first liveness-based "relies on power-on state" result listed 99 variables; it was an artefact (context-insensitive return edges, and the clear loop is an indexed store that the generic effects treat as a possible, not a certain, definition), so the clear loop is now modelled explicitly. Variables that are bases of indexed accesses were first labelled scratch; they are now class `T`. Pointers were first labelled timers; their `INC/DEC` is now "pointer advanced".

## 7. Limits and open questions
1. The roles are behavioural labels. Naming each of the 92 persistent variables needs the code that uses it (Phase VII); only the seven best-evidenced are named.
2. Whether `$04C0`, `$04C1`, `$202B` and `$2048` depend on power-on RAM (start-up does not clear them): needs a run with randomised RAM (Phase VI).
3. The 34 tables hide many more variables (their elements); array lengths and element meanings are Stage 47.
4. The `T`, `W` and `R` classes are conservative: indexed stores may reach an `R` variable, and reads in unreached code may use a `W` variable.
5. Liveness is context-insensitive: a variable can look persistent because of an impossible call path, so the persistent count is an upper bound and the scratch count a lower bound.

## Appendix: variable tables (generated by `python -I tools/variables.py --doc`)
Columns: functions touching the variable (r = readers, w = writers, `if` = shared with an interrupt handler); roles with their evidence.

### Persistent state (G1)
| Address | Name | Functions | Roles (evidence) |
|---|---|---|---|
| `$20` | `DliStep` | 3 (r 2, w 3) | counter-up (incremented 2 x); index-source (loaded into X or Y 2 x (index, loop bound or object selector)) |
| `$21` | `TitleState` | 5 (r 4, w 4) if | counter-up (incremented 2 x) |
| `$22` | `TwoPlayerFlag` | 5 (r 5, w 1) if | toggle (flipped with EOR #$01 and stored back (1 x)); index-source (loaded into X or Y 1 x (index, loop bound or object selector)); flag (set to none directly and toggled; read 6 x (tested with BEQ,BNE)) |
| `$23` | `GameLevel` | 4 (r 4, w 1) if | counter-up (incremented 2 x, compared with $03); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$24` |  | 2 (r 1, w 2) | flag (set to $00,$02; read 1 x (tested with BEQ)) |
| `$26` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $FF) |
| `$29` |  | 1 (r 1, w 1) | counter-up (incremented 1 x) |
| `$2A` |  | 1 (r 1, w 1) | counter-up (incremented 1 x) |
| `$2B` |  | 2 (r 2, w 1) | state/mode (set to 4 different constants ($00,$01,$02,$03)) |
| `$2C` |  | 3 (r 2, w 3) | counter-up (incremented 2 x) |
| `$2D` | `PlayerSwitchDelay` | 2 (r 2, w 2) | timer (DEC 2 x then branch on the result, reloaded from constants $30,$40); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$2E` |  | 2 (r 1, w 2) | flag (set to $00,$01; read 2 x (tested with BEQ,BNE)) |
| `$2F` |  | 1 (r 1, w 1) | counter-up (incremented 2 x) |
| `$30` |  | 1 (r 1, w 1) | timer (DEC 1 x then branch on the result, reloaded from constants $10,$40) |
| `$31` |  | 1 (r 1, w 1) | timer (DEC 1 x then branch on the result, reloaded from constants $07) |
| `$32` | `DecodeTemp` | 8 (r 8, w 7) | counter-down (decremented 1 x); accumulator (used as an operand of ADC/SBC 2 x); bit-field (bit-tested with BIT) |
| `$33` | `CurrentPlayer` | 16 (r 16, w 1) | index-source (loaded into X or Y 21 x (index, loop bound or object selector)); flag (set to $00,$01; read 25 x (tested with BEQ,BNE)) |
| `$35` |  | 2 (r 1, w 1) | - |
| `$40` |  | 1 (r 1, w 1) | pointer (pointer low byte: used with (zp),Y or (zp,X) 3 time(s)) |
| `$41` |  | 1 (r 1, w 1) | pointer (high byte of the pointer at $40) |
| `$42` |  | 2 (r 2, w 1) | pointer (pointer low byte: used with (zp),Y or (zp,X) 2 time(s)) |
| `$43` |  | 2 (r 2, w 1) | pointer (high byte of the pointer at $42) |
| `$44` | `InPtr` | 11 (r 11, w 8) | pointer (pointer low byte: used with (zp),Y or (zp,X) 17 time(s)); pointer-stepped (advanced with INC/DEC 1 x (walks through data)) |
| `$45` | `InPtr+1` | 11 (r 11, w 8) | pointer (high byte of the pointer at $44); pointer-stepped (advanced with INC/DEC 2 x (walks through data)) |
| `$46` | `OutPtr` | 9 (r 8, w 8) | pointer (pointer low byte: used with (zp),Y or (zp,X) 15 time(s)); pointer-stepped (advanced with INC/DEC 7 x (walks through data)) |
| `$47` | `OutPtr+1` | 9 (r 8, w 7) | pointer (high byte of the pointer at $46); pointer-stepped (advanced with INC/DEC 2 x (walks through data)) |
| `$4A` | `FrameWait` | 3 (r 2, w 3) if | flag (set to $FF; read 6 x (tested with BNE)) |
| `$4B` | `VblCount` | 2 (r 2, w 2) | counter-up (incremented 1 x); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$71` |  | 3 (r 3, w 1) | compared (compared with $01) |
| `$79` | `PauseFlag` | 2 (r 2, w 1) if | toggle (flipped with EOR #$FF and stored back (1 x)); flag (set to none directly and toggled; read 2 x (tested with BEQ)) |
| `$7A` |  | 2 (r 1, w 1) | accumulator (used as an operand of ADC/SBC 1 x) |
| `$7B` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $C0) |
| `$7C` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $02) |
| `$7D` |  | 2 (r 1, w 2) | flag (set to $00,$01; read 1 x (tested with BNE)) |
| `$7E` |  | 2 (r 1, w 1) if | index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$7F` |  | 2 (r 1, w 2) | flag (set to $00,$01; read 1 x (tested with BEQ)) |
| `$80` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $40) |
| `$81` |  | 1 (r 1, w 1) | counter-up (incremented 1 x, compared with $40); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$87` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $03) |
| `$88` |  | 2 (r 2, w 1) | bit-set/clear (bits changed with ORA #$80) |
| `$89` |  | 1 (r 1, w 1) | counter-up (incremented 2 x); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$8A` |  | 1 (r 1, w 1) | flag (set to $00; read 5 x (tested with BEQ)) |
| `$8C` |  | 2 (r 1, w 1) | flag (set to $01; read 1 x (tested with BNE)) |
| `$8D` |  | 2 (r 2, w 1) | counter-up (incremented 1 x); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$BC` |  | 1 (r 1, w 1) | accumulator (used as an operand of ADC/SBC 1 x); compared (compared with $28,$40) |
| `$BD` |  | 1 (r 1, w 1) | flag (set to $01,$02; read 1 x) |
| `$BE` |  | 1 (r 1, w 1) | flag (set to $01; read 1 x (tested with BNE)) |
| `$BF` |  | 1 (r 1, w 1) | stepped-by-constant (adjusted with SBC #$10); compared (compared with $40,$90) |
| `$C0` |  | 1 (r 1, w 1) | flag (set to $01,$02; read 1 x) |
| `$C1` |  | 1 (r 1, w 1) | counter-down (decremented 1 x) |
| `$C2` |  | 2 (r 1, w 2) | counter-up (incremented 1 x) |
| `$C3` |  | 4 (r 3, w 2) | counter-up (incremented 1 x) |
| `$C4` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $02) |
| `$C5` |  | 2 (r 1, w 2) | stepped-by-constant (adjusted with SBC #$03,SBC #$04) |
| `$C6` |  | 3 (r 1, w 2) | - |
| `$C7` |  | 2 (r 1, w 2) | counter-up (incremented 1 x) |
| `$C8` |  | 2 (r 2, w 2) | counter-up (incremented 1 x) |
| `$C9` |  | 2 (r 1, w 2) | counter-up (incremented 1 x, compared with $0F) |
| `$CA` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $07) |
| `$CB` |  | 2 (r 2, w 2) | counter-up (incremented 2 x, compared with $01,$02) |
| `$CC` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $60) |
| `$CD` |  | 1 (r 1, w 1) | hw-shadow (value written to hardware AUDF1); compared (compared with $6D) |
| `$CE` |  | 1 (r 1, w 1) | hw-shadow (value written to hardware AUDF1) |
| `$CF` |  | 1 (r 1, w 1) | timer (DEC 2 x then branch on the result, reloaded from constants $80); counter-updown (incremented 1 x and decremented 2 x) |
| `$D0` |  | 2 (r 2, w 1) | counter-up (incremented 1 x) |
| `$D1` |  | 2 (r 1, w 2) | hw-shadow (value written to hardware AUDF2); counter-up (incremented 1 x) |
| `$D2` |  | 2 (r 1, w 2) | flag (set to $00,$01; read 1 x (tested with BEQ)) |
| `$D3` |  | 2 (r 1, w 2) | counter-up (incremented 1 x, compared with $06); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$D4` |  | 2 (r 2, w 1) | flag (set to $00; read 2 x (tested with BNE)) |
| `$D5` |  | 2 (r 1, w 2) | counter-up (incremented 2 x); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$D6` |  | 2 (r 1, w 2) | - |
| `$D8` |  | 1 (r 1, w 1) | counter-up (incremented 1 x) |
| `$D9` |  | 1 (r 1, w 1) | timer (DEC 1 x then branch on the result, reloaded from constants $18) |
| `$DA` |  | 2 (r 1, w 2) | counter-up (incremented 1 x) |
| `$DB` |  | 3 (r 2, w 2) | counter-down (decremented 1 x) |
| `$DE` | `PassCounter` | 11 (r 10, w 3) | counter-up (incremented 2 x, compared with $04); index-source (loaded into X or Y 1 x (index, loop bound or object selector)); bit-field (bit-tested with $0F,$03,$07) |
| `$DF` |  | 2 (r 1, w 2) | timer (DEC 1 x then branch on the result, reloaded from constants $3C) |
| `$E0` |  | 1 (r 1, w 1) | counter-up (incremented 1 x, compared with $3C) |
| `$E1` |  | 1 (r 1, w 1) | counter-up (incremented 1 x) |
| `$E2` |  | 2 (r 1, w 1) | index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$E3` |  | 2 (r 1, w 1) | index-source (loaded into X or Y 1 x (index, loop bound or object selector)); flag (set to $00,$01; read 1 x (tested with BNE)) |
| `$E5` |  | 3 (r 3, w 3) | counter-down (decremented 3 x) |
| `$E6` |  | 3 (r 2, w 1) | index-source (loaded into X or Y 2 x (index, loop bound or object selector)) |
| `$E7` |  | 2 (r 1, w 1) | flag (set to $00,$01; read 1 x (tested with BNE)) |
| `$E8` |  | 2 (r 1, w 2) | timer (DEC 2 x then branch on the result, reloaded from constants $79) |
| `$E9` |  | 2 (r 1, w 2) | counter-up (incremented 1 x, compared with $0B) |
| `$EE` |  | 1 (r 1, w 1) | state/mode (set to 4 different constants ($01,$02,$04,$08), compared with $01,$02) |
| `$EF` |  | 1 (r 1, w 1) | - |
| `$F1` | `KeyCode` | 2 (r 1, w 1) if | - |
| `$F3` | `KeyEvents` | 2 (r 2, w 2) if | counter-up (incremented 1 x, compared with $07); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$04C0` |  | 3 (r 3, w 1) if | counter-up (incremented 1 x, compared with $01,$03); index-source (loaded into X or Y 3 x (index, loop bound or object selector)) |
| `$04C1` |  | 1 (r 1, w 1) | - |

### Inter-function communication (G2)
| Address | Name | Functions | Roles (evidence) |
|---|---|---|---|
| `$E4` |  | 5 (r 3, w 4) | index-source (loaded into X or Y 1 x (index, loop bound or object selector)); bit-field (bit-tested with BIT) |

### Private and shared scratch (L1, L2)
| Address | Name | Functions | Roles (evidence) |
|---|---|---|---|
| `$4C` |  | 1 (r 1, w 1) | pointer (pointer low byte: used with (zp),Y or (zp,X) 2 time(s)) |
| `$4D` |  | 1 (r 1, w 1) | pointer (high byte of the pointer at $4C) |
| `$5F` |  | 1 (r 1, w 1) | pointer (high byte of the pointer at $5E) |
| `$78` |  | 1 (r 1, w 1) | accumulator (used as an operand of ADC/SBC 1 x) |
| `$DC` |  | 1 (r 1, w 1) | flag (set to $FF; read 1 x) |
| `$DD` |  | 1 (r 1, w 1) | counter-updown (incremented 1 x and decremented 1 x) |
| `$EA` |  | 1 (r 1, w 1) | flag (set to $00,$FF; read 1 x (tested with BPL)) |
| `$EB` |  | 1 (r 1, w 1) | flag (set to $00,$FF; read 1 x (tested with BPL)) |
| `$EC` |  | 1 (r 1, w 1) | flag (set to $00,$FF; read 3 x (tested with BPL)) |
| `$ED` |  | 1 (r 1, w 1) | flag (set to $00,$FF; read 3 x (tested with BPL)) |

### Write-only and read-only in the reached code (W, R)
| Address | Name | Functions | Roles (evidence) |
|---|---|---|---|
| `$25` |  | 1 (r 0, w 1) | - |
| `$39` |  | 2 (r 0, w 2) | - |
| `$54` | `DliColour1` | 2 (r 2, w 0) | hw-shadow (value written to hardware WSYNC); index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$55` |  | 1 (r 1, w 0) | hw-shadow (value written to hardware WSYNC) |
| `$56` |  | 1 (r 1, w 0) | index-source (loaded into X or Y 1 x (index, loop bound or object selector)) |
| `$58` |  | 1 (r 0, w 1) | - |
| `$59` |  | 1 (r 0, w 1) | - |
| `$5A` |  | 1 (r 0, w 1) | - |
| `$5B` |  | 1 (r 0, w 1) | - |
| `$5C` |  | 1 (r 0, w 1) | - |
| `$5D` |  | 1 (r 0, w 1) | - |
| `$65` |  | 1 (r 1, w 0) | accumulator (used as an operand of ADC/SBC 1 x) |
| `$66` |  | 1 (r 1, w 0) | - |
| `$67` |  | 4 (r 4, w 0) | accumulator (used as an operand of ADC/SBC 4 x); index-source (loaded into X or Y 1 x (index, loop bound or object selector)); compared (compared with $74); bit-field (bit-tested with $07) |
| `$6A` |  | 1 (r 1, w 0) | accumulator (used as an operand of ADC/SBC 1 x) |
| `$6B` |  | 1 (r 1, w 0) | - |
| `$6C` |  | 4 (r 4, w 0) | hw-shadow (value written to hardware HPOSM3); accumulator (used as an operand of ADC/SBC 3 x); index-source (loaded into X or Y 1 x (index, loop bound or object selector)); bit-field (bit-tested with $03) |
| `$74` |  | 1 (r 0, w 1) | flag (set to $01; read 0 x) |
| `$75` |  | 1 (r 0, w 1) | - |
| `$76` |  | 1 (r 0, w 1) | - |
| `$85` |  | 1 (r 0, w 1) | - |
| `$86` |  | 1 (r 0, w 1) | flag (set to $02; read 0 x) |
| `$A1` |  | 1 (r 0, w 1) | - |
| `$A2` |  | 1 (r 0, w 1) | - |
| `$A3` |  | 1 (r 0, w 1) | hw-readback (stores a hardware read (RANDOM)) |
| `$A5` |  | 1 (r 0, w 1) | - |
| `$A6` |  | 1 (r 0, w 1) | - |
| `$A7` |  | 1 (r 0, w 1) | - |
| `$041C` |  | 1 (r 0, w 1) | flag (set to $00; read 0 x) |
| `$0495` | `DlRam+$15` | 1 (r 0, w 1) | - |
| `$0498` | `DlRam+$18` | 1 (r 0, w 1) | - |
| `$202B` | `ScoreLine+$2B` | 1 (r 1, w 0) | - |
| `$202E` | `ScoreLine+$2E` | 1 (r 0, w 1) | - |
| `$202F` | `ScoreLine+$2F` | 1 (r 0, w 1) | - |
| `$2048` | `ScoreLine+$48` | 1 (r 1, w 0) | - |
| `$204B` | `ScoreLine+$4B` | 1 (r 0, w 1) | - |
| `$204C` | `ScoreLine+$4C` | 1 (r 0, w 1) | - |

### Console variables used by the game (C)
| Address | Name | Functions | Roles (evidence) |
|---|---|---|---|
| `$00` | `POKMSK` | 2 (r 0, w 2) | table (also the base of an indexed access (2)); flag (set to $40; read 0 x) |
| `$04` | `ATRACT` | 1 (r 0, w 1) | - |
| `$05` | `SDLSTL` | 4 (r 0, w 4) | state/mode (set to 4 different constants ($01,$5F,$80,$DF)) |
| `$06` | `SDLSTH` | 4 (r 0, w 4) | state/mode (set to 4 different constants ($04,$86,$9E,$9F)) |
| `$07` | `SDMCTL` | 1 (r 0, w 1) | - |
| `$08` | `PCOLR0` | 5 (r 1, w 5) | table (base address of an indexed access (array in zero page or RAM)) |
| `$0C` | `COLOR0` | 2 (r 0, w 2) | table (also the base of an indexed access (1)) |
| `$0D` | `COLOR1` | 1 (r 0, w 1) | - |
| `$0F` | `COLOR3` | 3 (r 0, w 3) | state/mode (set to 3 different constants ($2A,$44,$DC)) |
| `$11` | `PADDL0` | 1 (r 1, w 0) | table (base address of an indexed access (array in zero page or RAM)) |
| `$12` | `PADDL1` | 1 (r 1, w 0) | table (base address of an indexed access (array in zero page or RAM)) |
| `$0204` | `VVBLKD` | 1 (r 0, w 1) | - |
| `$0205` | `VVBLKD+1` | 1 (r 0, w 1) | - |
| `$0206` | `VDSLST` | 3 (r 0, w 3) | state/mode (set to 3 different constants ($1C,$4F,$A2)) |
| `$0207` | `VDSLST+1` | 3 (r 0, w 3) | - |
| `$020A` | `VKEYPD` | 1 (r 0, w 1) | - |
| `$020B` | `VKEYPD+1` | 1 (r 0, w 1) | - |

