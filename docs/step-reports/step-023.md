# Step 23 report: Calling conventions and function relationships (Stages 39 and 40); completes Phase IV

- **Step completed:** Consolidated the calling conventions and built the function relationship map: frame schedule, subsystems, hardware ownership, the interrupt interface and the keyboard/menu state machine.
- **Approach:** `tools/relations.py` (stack and flag discipline, zero-page conventions, call cones, hardware ownership, interface variables, 15 invariants); the ROM's own keyboard handler and buffer-copy functions run in the simulator; five evidence-based names added.
- **Findings:** F-142 to F-155; see `docs/conventions-and-relations.md`. Key results: no global calling convention; stack use at most 40 of 256 bytes; the keyboard handler's full behaviour (debounce, 1-2 player key, game-level key stepping 1,2,4,6,8,10,12,0, START, PAUSE, RESET) obtained by simulating the ROM's code; the title/game display lists have 4 and 5 interrupt lines matching the handler steps; one function reads the random generator.
- **Files affected:** Created `tools/relations.py`, `docs/conventions-and-relations.md`, this report. Updated `tools/sim6502.py` (several stop addresses), `tools/annotations.py` (5 names), `docs/annotation.md`, `docs/symbols.md`, findings, test log, glossary, inventory, progress. Local only: `analysis/db/relations.csv`, `analysis/step23/`.
- **Verification:** T-099 to T-106; four ROM-mutation tests detected; bit-exact gate passes.
- **Results:** Passed.
- **Phase IV (Stages 31-40) is complete.**
- **Outstanding issues:** key labels and the firmware's key-code table are hypotheses; meaning of `$21`'s values and the main-pass routines; ROM revision; SHA-1 external matches.
- **Proposed next step:** Phase V (data structures and semantic reconstruction, Stages 41-50). Step 24 (Stages 41-43): global variable identification, local (scratch) variable identification and register usage analysis: give every RAM and zero-page variable a role (state, counters, pointers, timers, scratch) with evidence, and name the ones that can be named with confidence.
