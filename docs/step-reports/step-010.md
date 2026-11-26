# Step 10 report: CPU and instruction set identification (Stages 13 and 14)

- **Step completed:** Determined the processor family and instruction set from the code itself.
- **Approach:** Wrote a recursive-descent tracer with its own table of the 151 documented NMOS 6502 opcodes; cross-checked with cc65's `da65`; traced the firmware too; searched public sources for the platform's CPU.
- **Findings:** F-034 to F-041; details in `docs/cpu-and-instruction-set.md`. The reached code (57% of the non-erased bytes) uses only documented NMOS 6502 opcodes; decimal mode is used; GTIA/ANTIC/POKEY ranges are accessed.
- **Files affected:** Created `tools/trace_opcodes.py`, `docs/cpu-and-instruction-set.md`, this report. Updated findings, test log, glossary, inventory, progress. Local only: `analysis/step10/`.
- **Verification:** T-021 to T-025 (see test log).
- **Results:** Passed, with the limit that the claim holds for the reached code only.
- **Outstanding issues:** 42.8% of non-erased bytes not yet classified; handler roles unproven; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 11 (Stages 15 and 16): document the operating environment and hardware dependencies (what the game expects from the console).
