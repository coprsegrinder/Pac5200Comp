# Step 22 report: Function calls, parameters and return values (Stages 36-38)

- **Step completed:** Built the function-level call graph, determined the parameters and return values of all 107 functions, and validated the result dynamically with a 6502 simulator.
- **Approach:** `tools/effects.py` (instruction effects), `tools/calling.py` (whole-program liveness with call summaries; `--validate` dynamic soundness test), `tools/sim6502.py` (simulator, itself tested against the ROM's own decoders). Generated one signature comment per function into the source.
- **Findings:** F-131 to F-141; see `docs/calling.md`. No recursion; the keyboard handler makes no calls and restarts via jumps; no uniform calling convention; most results leave through memory; the decoder helpers' signatures match their code; 93 functions simulated with no unsoundness.
- **Bugs found:** one real bug in my analysis (fall-through into another function), found by the simulator test and fixed; one flaw in my test (pass-through registers) fixed.
- **Files affected:** Created `tools/effects.py`, `tools/sim6502.py`, `tools/calling.py`, `docs/calling.md`, this report. Updated `tools/gen_disasm.py`, `docs/disassembly.md`, findings, test log, glossary, inventory, progress. Local only: `analysis/db/calling.csv`, `analysis/step22/`.
- **Verification:** T-091 to T-098; bit-exact gate passes.
- **Results:** Passed.
- **Outstanding issues:** meaning of the memory parameters; data shared with interrupt handlers; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 23 (Stages 39 and 40): calling convention reconstruction (consolidate the observed conventions: preserved registers, argument registers, zero-page scratch use, stack use) and a function relationship map (dependencies and execution order: who runs when, per frame and per state).
