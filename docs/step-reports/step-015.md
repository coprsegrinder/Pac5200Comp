# Step 15 report: Binary loading, structure and initial code/data map (Stages 21-23)

- **Step completed:** Defined the loaded memory model, built a verified region database for the whole ROM, and made the first code-versus-data map.
- **Approach:** `tools/build_regions.py` (build and `--check`); refactored `tools/memory_map.py` slightly to share display-list detection; two heuristic scans for unreached code (straight-line decode, pointer words).
- **Findings:** F-077 to F-081; see `docs/regions-and-code-data-map.md`. 39 regions cover the ROM exactly; code = the 12 traced spans; no convincing unreached code; ~2.9 KB of unclassified data in 13 regions; one correction to an earlier note (F-080).
- **Files affected:** Created `tools/build_regions.py`, `docs/regions-and-code-data-map.md`, this report. Updated `tools/memory_map.py`, `docs/toolchain-clues.md` (correction), findings, test log, glossary, inventory, progress. Local only: `analysis/db/` (the database), `analysis/step15/`.
- **Verification:** T-044 to T-050 (build, three negative tests, refactoring diff, scans, regression).
- **Results:** Passed.
- **Outstanding issues:** Purpose of the 902-byte pre-entry block and the 710-byte zero block; table boundaries inside code; dynamic confirmation; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 16 (Stages 24 and 25): classify the data regions in detail (what each table is, from how the code reads it) and document the code entry points.
