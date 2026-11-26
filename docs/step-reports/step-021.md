# Step 21 report: Loop identification and function boundaries (Stages 34 and 35)

- **Step completed:** Cut the program into 107 non-overlapping functions and identified, classified and verified all 97 loops; found the main game loop.
- **Approach:** `tools/functions.py` (tail calls and tail functions until no block is shared), `tools/loops.py` (dominators, natural loops, nesting, classification, property check). Six names added to the annotation layer.
- **Findings:** F-121 to F-130; see `docs/functions-and-loops.md`. Main loop at `$850B`; start-up is a chain `Start -> $8391 -> $8497`; five frame-wait loops; 6 irreducible edges in 5 functions.
- **Bugs found in my tool:** a self-loop body was computed with the head's outside predecessors (T-086); fixed.
- **Files affected:** Created `tools/functions.py`, `tools/loops.py`, `docs/functions-and-loops.md`, this report. Updated `tools/annotations.py`, `docs/annotation.md`, findings, test log, glossary, inventory, progress, `docs/symbols.md`. Local only: `analysis/db/functions.json/csv`, `loops.csv`.
- **Verification:** T-082 to T-090; bit-exact gate passes.
- **Results:** Passed.
- **Outstanding issues:** Meaning of the main-loop paths and routines; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 22 (Stages 36-38): function call identification (the call graph at function level), parameter analysis (what each function expects in registers and zero page) and return value analysis.
