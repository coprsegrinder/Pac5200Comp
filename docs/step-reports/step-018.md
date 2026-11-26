# Step 18 report: Instruction boundary verification and code/data separation (Stages 28 and 29)

- **Step completed:** Verified the instruction boundaries with six independent checks; refined the data classification with exact table sizes and pointer tables.
- **Approach:** `tools/verify_boundaries.py` (incl. address-by-address comparison with `da65`); `tools/table_extents.py` (loop bounds, pointer tables) integrated into `tools/build_regions.py`.
- **Findings:** F-098 to F-106; see `docs/code-data-separation.md`. All checks pass; unclassified data fell from 1,891 to 1,234 bytes; 21 tables have exact sizes; three pointer tables parsed; six 12-byte shape records identified.
- **Files affected:** Created `tools/verify_boundaries.py`, `tools/table_extents.py`, `docs/code-data-separation.md`, this report. Updated `tools/build_regions.py`, `docs/data-classification.md`, findings, test log, glossary, inventory, progress. Local only: `analysis/db/`, `analysis/step18/`, generated source.
- **Verification:** T-063 to T-069; the bit-exact gate passes.
- **Results:** Passed.
- **Outstanding issues:** 1,234 unclassified bytes (need run-time information); code/data split confirmed by tracing only; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 19 (Stage 30): disassembly annotation: meaningful comments and inferred names for hardware registers, console variables, the vectors, the decoders and fixed data structures, with each name marked `inferred`; the gate must still pass.
