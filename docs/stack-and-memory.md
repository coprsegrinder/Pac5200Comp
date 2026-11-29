# Stack and memory management (Stages 44 and 45)

Tool: `python -I tools/stack_heap.py` (report; writes `memory_use.csv` locally), `--check` (19 invariants), `--doc` (the table in the appendix). Builds on `docs/conventions-and-relations.md` (stack bounds), `docs/variables.md` (variable lifetimes) and `docs/pointers.md` (pointer targets). Static analysis of the reached code plus runs in the 6502 simulator (`tools/sim6502.py`, which now also records the deepest stack use). Addresses are program addresses (ADR-0004).

## 1. The stack (Stage 44; F-166 to F-169)
**What is on the stack.** Only three things: return addresses of `JSR` (2 bytes), register saves with `PHA`/`PLA` (10 pairs in total) and interrupt frames. The census is `JSR` 135, `RTS` 104, `PHA` 10, `PLA` 10, `RTI` 3, `TXS` 2. There is **no** `PHP/PLP`, **no** `TSX`, **no** direct access to the stack page `$0100-$01FF`, **no** indirect jump and no return-address dispatch (`PHA` of an address followed by `RTS`). So the stack holds no local variables, no parameters and no allocated temporaries: the question "which locals live on the stack" has the answer *none* (confirming F-162).

**Register saves.** `$751C` pushes A and X (2 bytes), `$854F` and `$85A2` push A, X and Y (3 bytes each), `$935C` and `$93CF` one pair each (save of A around a calculation, `$935C` uses decimal mode).

**Frames** (the CPU pushes the return address and the status register on every interrupt; the firmware's own routine has already pushed A, X, Y when it calls the vertical-blank and keyboard handlers, which is why those two handlers end by pulling three registers; that firmware half is inferred from the handlers, not from the firmware code: Hypothesis):
| Context | Bytes on the stack at its deepest point |
|---|---|
| `JSR` | 2 (return address minus 1) |
| Display-list interrupt `$751C` / `$854F` / `$85A2` | 3 (CPU) + 2 / 3 / 3 (own pushes) = 5 / 6 / 6, nothing deeper (these handlers call nothing) |
| Vertical-blank handler `$85D1` | 3 (CPU) + 3 (firmware) = 6, calls nothing |
| Keyboard interrupt `$85E5` | 3 (CPU) + 3 (firmware) + its own calls (at most 11) |
| Main flow | at most 11 below the stack reset (start-up chain 11, main phase `$8497` 11) |

**Balance (F-166, Confirmed).** A dataflow over every path of every function shows that pushes and pulls balance: **all 107 functions leave the stack at net 0 at every `RTS`** (a push inside a loop would grow without bound and is reported). The display-list handlers leave at net 0 at `RTI`; the vertical-blank and keyboard handlers (and the shared exit `InterruptExit` `$85CB`) leave at net -3, i.e. they pull exactly the three bytes the firmware pushed.

**Worst case (F-167, Confirmed).** Main flow 11 + keyboard interrupt 17 (3 + 3 + handler 11) + two nested non-maskable interrupts of at most 6 each = **40 of the 256 bytes**. The simulator ran 94 functions with random inputs: the deepest use observed never exceeded the static bound of the function, and the bound was reached exactly in 69 (T-118).

**Stack resets and abandoned frames (F-168).**
- `TXS` occurs twice: `$84A0` (restart path, X = `$FF` left over by the clear loop `$849B-$849E`; no `JSR` is executed between the entry `$8497` and this `TXS`) and `$8513` (every main-loop pass sets S = `$FF`).
- The keyboard handler's START and RESET keys leave by a **jump** to `$8497` or `$8391` instead of `RTI` (after `CLI`): the interrupt frame (6 bytes) is abandoned and the stack pointer is reloaded by `TXS`. On the RESET path (`$8391`) up to 4 more bytes are used before `$84A0`, so at most 10 stale bytes exist for a moment. Nothing is lost because everything is re-initialised.
- Because the main loop sets S at every pass, an abandoned frame can never accumulate.

**For the port.** The stack can be replaced by the host's call stack: functions are balanced, there is no stack data and no dispatch through the stack. The only non-local control transfers to reproduce are the two restart jumps from the keyboard handler (a `longjmp`-like restart of the main flow).

## 2. Memory management (Stage 45; F-170 to F-173)
**Verdict: static allocation only; there is no heap and no allocator (F-170, Confirmed for the reached code).** Evidence:
1. Every store to RAM is to a known address: all direct stores lie in a named variable, buffer or area (`--check`); indexed stores have a fixed base; the five zero-page pointers that are used for stores (`$40`, `$42`, `OutPtr` `$46`, `$4C`, `$5E`) have statically known targets: the decoder outputs (`TitleMaster`, `RamFontA/B`), `ScreenBuf` (`$5E` through the 25-entry row table, `OutPtr` near `$0F92`) and the player/missile pages (`$40`, `OutPtr` with a high byte of `$23`/`$24`/`$25`, `$4C`; `$42` is `$41` plus a returned count, a page near `$24`: Hypothesis). See `docs/pointers.md`.
2. No code keeps a free list, a size header or a bump pointer that grows across calls: the only pointers that move do so inside one routine (decoder input and output, row and sprite copies) and are reloaded from constants or tables before every use.
3. The stack is not used as data memory (section 1).
4. Sizes are fixed: every loop that clears or copies memory has a constant length (11 clear loops, all fixed).

**How memory is claimed, reused and released.** Memory is never freed; it is overwritten by fixed-size block operations at three nested moments:
| Moment | Block operations (code) |
|---|---|
| Program start and every restart | zero page `$20-$FF` cleared (224 bytes, `$8408`); `$2039-$203E` cleared; the two RAM fonts `$1800-$1BFF` and `$3000-$33FF` zeroed, then filled by the decoders (`$8003`, `$9DF9`) and a raw copy (`$18A8`); "HIGH SCORE" copied to `$200F`; title master `$0800` decoded from `$81E1` |
| Start of each game (`$8497`) | zero page `$28-$47` cleared (32 bytes, `$849B`); `$0400-$041F` cleared (32 bytes, `$84A8`); colour table copied to `$53-$56`; `TitleMaster` copied to `ScreenBuf` and saved to `BackupA` and `BackupB` |
| Start of each screen (`$8DBB`) | all five player/missile pages cleared (`ClearSpriteMemory` `$90FD`, new name); zero page `$5E-$FF` cleared (162 bytes, `$8DC0`); the 20-byte block `$9BB2` copied to `$5E-$71`; sprite and colour parameter blocks copied |
This refines the lifetimes of Step 24: zero-page variables below `$28` and `$48-$5D` live for the whole program run, `$28-$47` for one game, `$5E-$FF` for one screen. (`$28-$47` includes `CurrentPlayer` `$33`, the per-player tables `$34-$3E` and `PlayerSwitchDelay` `$2D`; `$5E-$FF` includes the position and object variables.) The simulator confirms the three zero-page clear loops (writes zero to exactly `$20-$FF`, `$28-$47` and `$5E-$FF`, T-119) and that `$90FD` clears `$2300-$27FF` and returns A = 0.

**Reuse (overlays).** Several areas have more than one producer at different times: `ScreenBuf` is filled from `TitleMaster` (`$9122`), from the two backups (`$8A47`, `$8A71`) and by the screen routines; the backups are written by `$9140` and `$915E`; the player/missile pages are cleared and refilled for every screen. The hypothesis of Step 14 that `$2400-$24F0` serves both as player 0 memory and as screen memory of the RAM display list is neither confirmed nor rejected by this step.

**RAM that nothing touches (F-172, Confirmed for the reached code).** 24 of the 64 pages: `$0300`, `$0600`, `$0700`, `$2200`, `$2800-$2F00` (8 pages) and `$3400-$3F00` (12 pages). These match the "free as far as known" ranges of `docs/memory-map.md`; the firmware uses `$3C80-$3CA1` for its banner before the game starts.

**Phases (appendix table).** The start-up code writes only the fonts, the title master and fixed blocks; interrupt handlers write only game zero page (nine variables) and read the display-list parameters; everything else is the main flow.

## 3. Verification (T-117 to T-120, T-124)
- Invariants (`--check`, 19): no stack-page access, no `TSX/PHP/PLP`, no indirect jump; balance of all 107 functions; handler `RTI` nets; paired `PHA/PLA`; exactly two `TXS`; no `JSR` before the `TXS` at `$84A0`; keyboard handler exits; combined bound below 40 bytes; dynamic depth; the three clear loops and `$90FD` in the simulator; every direct store known; every store pointer resolved; pointer stores in allowed areas; fixed-size clear loops; three mutation tests (a `PHA` in place of a `CLC`, removing the `PLA` of `$93CF`, removing the main loop's `TXS`: all detected).
- A first version of the balance analysis did not terminate on the PHA mutation (a push in a loop); a bound on the depth was added so that this is reported as an overflow (T-124).

## 4. Limits and open questions
1. The firmware's own stack use before the game starts and in its interrupt routines is not analysed (the firmware is not part of the project); the 40-byte bound assumes the firmware pushes the 3 registers as the handlers imply.
2. `$42`'s page is a computed value; its target is a hypothesis.
3. Runtime behaviour (which pages are actually written over a play session) needs the emulator (Phase VI).

## Appendix: who writes and reads each area (generated by `python -I tools/stack_heap.py --doc`)
Phases: start-up (Start chain), main (main flow), interrupt (handlers and their cones).

| Area | Written by (phase) | Read by (phase) |
|---|---|---|
| console zero page ($00-$1F) `$0000` (32 bytes) | direct main/start-up; indexed main/start-up | indexed main |
| game zero page ($20-$FF) `$0020` (224 bytes) | direct interrupt/main/start-up; indexed main | direct interrupt/main/start-up; indexed main |
| console RAM vectors `$0200` (32 bytes) | direct main/start-up | - |
| variables $0400-$047F `$0400` (128 bytes) | direct main; indexed main | pointer main/start-up |
| DlRam `$0480` (64 bytes) | direct main; indexed main | indexed main |
| TitleMaster `$0800` (1024 bytes) | pointer main/start-up | indexed main |
| ScreenBuf `$0C00` (1024 bytes) | direct main; indexed main; pointer main/start-up | indexed main; pointer main |
| BackupA `$1000` (1024 bytes) | indexed main | indexed main |
| BackupB `$1400` (1024 bytes) | indexed main | indexed main |
| RamFontA `$1800` (1024 bytes) | indexed start-up; pointer main/start-up | - |
| GameScreen `$1C00` (512 bytes) | direct main; indexed main | - |
| ScoreLine `$2000` (256 bytes) | direct main; indexed main/start-up | direct main; indexed main |
| PmMissiles `$2300` (256 bytes) | direct main; indexed main; pointer main/start-up | direct main; indexed main |
| PmPlayer0 `$2400` (256 bytes) | indexed main; pointer main/start-up | pointer main |
| PmPlayer1 `$2500` (256 bytes) | indexed main | - |
| PmPlayer2 `$2600` (256 bytes) | indexed main | - |
| PmPlayer3 `$2700` (256 bytes) | indexed main | - |
| RamFontB `$3000` (1024 bytes) | indexed start-up; pointer main/start-up | - |
