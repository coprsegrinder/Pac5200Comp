# Branches, jump destinations and the control-flow graph (Stages 31, 32 and 33)

Tool: `python -I tools/build_cfg.py` (builds, self-checks and reports; the graph itself, `analysis/db/cfg.json` with CSV copies, is derived material and stays local). `--check` verifies a saved graph, `--dot ADDR` prints one routine as Graphviz DOT. All addresses are program addresses (ADR-0004). Static view of the 3,369 instructions of the 12 code regions.

## 1. Branch identification (Stage 31)
| Transfer | Count | Notes |
|---|---|---|
| Conditional branches | 634 | `BNE` 271, `BEQ` 162, `BPL` 82, `BCC` 66, `BCS` 31, `BMI` 21, `BVS` 1, `BVC` 0 |
| of which backward | 145 | loops or retries; none branches to itself (no `BNE *` busy-wait) |
| of which forward | 489 | |
| crossing a page boundary | 47 | one extra cycle each |
| `JMP` (absolute) | 76 | 22 backward, 54 forward, none between the two 8 KB halves |
| `JSR` | 135 | to 80 distinct routines |
| `RTS` / `RTI` | 104 / 3 | |
| Indirect `JMP (addr)` | 0 | |
| `BRK` | 0 | |
Branch distance: median 10 bytes, maximum 117 (the 6502 limit is about 128). 15 conditional branches are the long-branch idiom (a short branch over a 3-byte `JMP`, F-054). Three `JSR`s are immediately followed by `RTS` (tail-call pattern). PHA/PLA appear 10 times each, as balanced register saves in the handlers.

## 2. Jump destinations (Stage 32)
- All **845 direct transfers** (634 branches, 76 jumps, 135 calls) resolve to the first byte of an instruction in a code region (F-113; same fact as check 3 of `tools/verify_boundaries.py`, now also by block).
- **No indirect jumps** and **no computed transfers**: a search for the push-address-and-`RTS` idiom (two or more `PHA` and no `PLA` before an `RTS` in one block) found nothing. Control flow of the reached code is therefore completely static: the only indirect control transfers in the whole system are the firmware's jumps through the RAM vectors into the five handlers (F-061, F-087).
- Consequence: the CFG below is exact for the reached code; nothing is hidden behind a dispatch table.

## 3. The control-flow graph (Stage 33)
- **1,070 basic blocks** (a block ends at a branch, `JMP`, `RTS`/`RTI`, or where the next instruction is a branch/jump target); mean 3.1 instructions, median 2, maximum 31; 221 blocks hold a single instruction.
- **1,597 edges:** 887 fall-through, 634 taken-branch, 76 jump; plus **135 call edges** (not mixed into the intra-routine graph). Block endings: conditional branch 634, `JMP` 76, `RTS` 104, `RTI` 3, join/fall-through 234, `JSR` 19.
- **Reachability:** every block is reachable from the 6 roots (entry vector and five handlers) following branches, jumps and calls: 0 unreachable blocks (F-115).
- **Routines:** 86 entry points (6 roots and 80 `JSR` targets); a routine's body is the set of blocks reachable from its entry without following calls.
| Root | Blocks | Bytes |
|---|---|---|
| `Start` `$8386` | 46 | 457 |
| `KeyboardHandler` `$85E5` | 67 | 559 (its body includes the jump back into start-up) |
| `DliHandler_854F` `$854F` | 10 | 83 |
| `DliFontSwitch` `$85A2` | 5 | 47 |
| `VBlankHandler` `$85D1` | 4 | 26 |
| `DliPlayfieldColours` `$751C` | 1 | 50 |
- **Complexity (cyclomatic number E - N + 2 per routine):** median 5, maximum 85. Most complex: `$87D3` (85; 189 blocks, 272 edges, 1,255 bytes), `$7000` (47), `$85E5` (39), `$7200` (31), `$97B4`, `$9667` (28 each).
- **Overlapping routines (F-118):** 230 of the 1,070 blocks belong to more than one routine body, because hand-written routines jump into each other or share tails. Grouping entries whose bodies overlap by at least half of the smaller one gives 9 families covering 42 entries; the largest has 16 entries (`$87D3`, `$8A33`, `$8CB1`, `$8D2C`, `$8D36`, `$8D63`, `$8D66`, `$8D75`, `$8D93`, `$8DAB`, `$903F`, `$917C`, ...) with 271 blocks in total, a second has 8 entries (`$9633`-`$99B1`, 61 blocks), and `$86B2/$86CC/$8700/$8702` is the decoder family (F-084). `$8386` and `$85E5` form a family because the keyboard handler can restart start-up.
- **Loops and structure (dominator analysis, F-119):** 149 natural-loop back edges (head dominates tail) in 51 routines; **6 retreating edges that are not back edges (irreducible control flow)** in 5 routines: `$87D3` (`$8856 -> $8832`), `$8F5F` (`$94E1 -> $94D4`), `$8FEA` (`$9027 -> $901A`), `$917C` (`$91AD -> $91A4`) and `$97B4` (`$97C4 -> $97C0`, `$97E0 -> $97DC`). Irreducible spots are where code jumps into the middle of a loop; they must be preserved when the logic is later reimplemented (Phase VIII). Loops themselves are examined in Stage 34.
- Block lists, edges and routine bodies are in the local graph file for use by the next stages.

## 4. Verification (F-116, F-117)
`python -I tools/build_cfg.py --check` verifies a graph against the ROM with seven checks: blocks partition the code (counts of instructions and bytes), all blocks start and end on instruction boundaries, every edge target is a block and fall-through edges go to the physically next block, terminator and edge-set agreement for every block (a conditional branch has exactly fall and taken, `JMP` one jump edge, `RTS`/`RTI` none, others one fall edge), calls target blocks, no unreachable blocks and no unresolved targets, an **independent instruction-level reachability** (walking instruction successors only) reaches all 3,369 instructions, and the saved graph equals a fresh build.
Seven injected faults are all detected (T-077): a removed edge, a retargeted edge, a fall-through relabelled as a jump, a block declared unreachable, a changed instruction count, a call to a non-block, and a graph built from a different ROM.

## 5. Limits and open questions
1. The graph covers reached code only (F-079 argues essentially all code is reached).
2. The roots are the entry vector and five handlers. The firmware's calls into them are indirect; the graph does not model the interrupt scheduling (when the display-list, vertical-blank and keyboard handlers interrupt the main flow), which matters for data sharing (Phase V and VI).
3. Routine boundaries are approximate where routines overlap (230 shared blocks); Stage 35 refines function boundaries.
