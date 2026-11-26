# Loops and function boundaries (Stages 34 and 35)

Tools: `python -I tools/functions.py` (Stage 35; `--check` verifies a saved partition) and `python -I tools/loops.py` (Stage 34). Inputs: the control-flow graph of Step 20 (`docs/control-flow.md`). Outputs (`functions.json/csv`, `loops.csv`, local `analysis/db/`) are derived material. Addresses are program addresses (ADR-0004). Static view of the reached code (3,369 instructions).

## 1. Function boundaries (Stage 35)
**Method.** In Step 20 the 86 routine entries overlapped heavily (230 shared blocks). Here every basic block is assigned to exactly one **function**: entries are the roots and the `JSR` targets; a branch or jump into another function's entry is a *tail call* and ends the body; blocks still reachable from two or more functions without being an entry (shared tails) become entries of their own (*tail functions*), repeated until nothing is shared.
**Result (F-121, F-124):**
| | |
|---|---|
| Functions | **107**: 6 roots, 80 subroutines, 21 tail functions |
| Coverage | all 1,070 blocks, 3,369 instructions, 6,927 bytes; each block in exactly one function |
| Tail-call edges (jump or branch into another function's entry) | 78 |
| Size | median 30 bytes, mean 65, smallest 1, largest 814 |
| Return points | 12 functions have several returns; 38 have none (they end in a jump or restart); 79 are leaf functions (call nothing) |
| Non-contiguous | 7 functions occupy more than one address range |
Largest functions: `$87D3` (814 bytes, 122 blocks, 28 calls; three address ranges), `$7200` (483), `$7000` (419), tail function `$8391` (262), `$9224` (262), `$8A33` (240), `$8F5F` (210), `$9A06` (206), `$8719` (186), tail function `$8497` (184).
**The 21 tail functions (F-125):**
- **Start-up is three functions in a chain:** `Start` (`$8386`, a short prelude), the tail function `$8391` (262 bytes: set-up and initialisation; entered from `Start` and from the keyboard handler, which can restart the game) and the tail function `$8497` (184 bytes; entered from `$8391` and the keyboard handler) which contains the **main loop** (section 2).
- **`InterruptExit`** (`$85CB`, 6 bytes) is the shared "pull Y, X, A and return" code entered from three handlers (`$85A2`, `$85D1`, `$85E5`).
- **Larger shared tails:** `$905C` (108 bytes, shared by `$87D3` and `$903F`), `$746D` (77 bytes, shared by `$744B` and `$746A`), `$964E` (13 bytes, entered by four functions of the `$9633-$99B1` family), `$86A6`, `$9218`, `$8D99`, `$8DB1`.
- **Eleven tail functions have at most 4 bytes** (`$744A`, `$74AC`, `$8708`, `$8DBA`, `$8F5E`, `$90F1`: a single `RTS`; `$90EE`, `$903B`, `$9534`, `$966D`, `$9677`): branches to a shared return, a typical hand-written idiom.
The partition is verified (T-084): every block in exactly one function, every call targets a function entry, no branch jumps into the middle of another function, every body is connected from its entry, totals equal the graph, and the saved partition equals a fresh build. Five injected faults (a block removed, a block in two functions, a changed total, a different ROM, a removed subroutine) are detected (T-085).

## 2. Loops (Stage 34)
**Method.** Per function: natural loops from back edges (the head dominates the tail), merged by head; nesting from body containment; classification by what the loop body does. Each loop passes a property check (head dominates every block of the body, no entry except through the head, every tail returns to the head); four injected defects are detected (T-087).
**Result (F-122, F-126 to F-128):** **97 loops** in 45 of the 107 functions.
| Kind | Loops | Meaning |
|---|---|---|
| copy/fill | 63 | small counted loop (at most 16 instructions) that stores through an indexed or pointer address: copies, clears, table set-up |
| counted, with calls | 9 | counted loop whose body calls routines |
| with calls | 7 | loop calling routines, no simple counter |
| general | 8 | retry or state loops |
| wait (polling) | 5 | polls a location until it changes |
| counted | 3 | counter loop without stores |
| counted, large body | 2 | counted loop with more than 16 instructions |
- **Five waiting loops, all on the frame flag** (`FrameWait`, zero page `$4A`): `$7228`, `$72A9`, `$73A6`, `$73B4` (in the screen set-up function `$7200`) and `$84CF` (in `$8497`): each waits until the vertical-blank handler clears the flag (F-089). They are named `WaitFrame_xxxx` in the source.
- **The main game loop** (F-123): head `$850B` in function `$8497`. Reading the code: it waits for the frame flag, re-arms it, **sets the stack pointer to `$FF` every frame** (`TXS` with X = `$FF`, so a restart or an aborted routine never leaks stack), selects the firmware font, and then calls the game-logic routines (`$8B23` twice, `$8719` or the 1,255-byte `$87D3`, `$8B45`, ...); `$79 <> 0` and `$21 <> 0` choose other paths (probably pause/attract states; not yet analysed). It is named `MainLoop`. The same head merges with the frame wait, so the loop table lists it as a loop with calls (30 instructions).
- **Nesting:** 88 loops at depth 1, 7 at depth 2, 2 at depth 3 (deepest 3); 6 loops contain other loops. The largest loop is in `$7200` (head `$7257`, 136 instructions, with calls, 4 inner loops), then `$72A5` (99, counted, with calls) and `$96FE` (69).
- **Counted loops:** 66 counted loops; 45 have a known iteration count from the preceding `LDX/LDY #n`. Counts seen: 16 (10 loops: the 16-byte shape windows), 4 (9 loops), 8, 32 (3 each), 10 (3), 3, 6, 7, 20 (2 each), and single loops of 0, 5, 9, 11, 14, 21, 22, 25, 29.
- **Timing-sensitive code:** the only loop that reads hardware registers is the counted loop at `$887E` (39 instructions, inside `$87D3`); the `WSYNC` writes of the interrupt handlers are all outside loops. The only loop inside a handler is the three-instruction clear loop of the display-list handler `$854F`, which is step-driven by `DliStep`: step 0 selects font `$30` and sets two colours after a `WSYNC`, steps 1 and 2 set further colours, later steps clear the colour registers (F-128).
- **Irreducible control flow (F-129):** the 6 retreating edges that are not back edges lie in five functions (`$87D3`: `$8856 -> $8832`; `$8F5F`: `$94E1 -> $94D4`; `$8FEA`: `$9027 -> $901A`; `$917C`: `$91AD -> $91A4`; `$97B4`: `$97C4 -> $97C0` and `$97E0 -> $97DC`). Such spots jump into the middle of a loop and must be preserved in the reimplementation.

## 3. Findings that change earlier statements
- Step 16 and Step 20 described `$8386` and `$85E5` as two roots whose call trees reach everything. They are in fact entries into the same chain `Start -> $8391 -> $8497 (main loop)`; the keyboard handler restarts at `$8391`/`$8497`.
- Step 20's "86 routines" is replaced by the 107-function partition for later work; the 86-entry view remains valid for call counts.

## 4. Limits and open questions
1. Functions overlap in the original code (hand-written); the partition is one consistent way to cut it, not a statement about the programmer's intent. Tail functions are named by address only (Stages 36-40 will describe them).
2. The loop classification is heuristic (the kinds are by body shape). Iteration counts are only known when the counter is initialised by an immediate just before the loop.
3. The meaning of the paths in the main loop (`$79`, `$21`, `$28`, `$C3`) and of the called routines is analysed in Phases V-VII.
