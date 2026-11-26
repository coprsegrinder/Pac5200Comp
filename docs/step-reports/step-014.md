# Step 14 report: Memory layout reconstruction (Stage 20); completes Phase II

- **Step completed:** Built a RAM and ROM map from the reached code: buffers, screens, display lists, character sets, sprite memory, ROM classes.
- **Approach:** `tools/memory_map.py`: RAM usage by page, video set-up constants, display-list decoder, block-copy loop detection, ROM classification.
- **Findings:** F-070 to F-076; see `docs/memory-map.md`. Highlights: four display lists decoded; three character sets (ROM font at `$5C00`, firmware font, RAM font at `$1800`); playfield buffers with save/restore copies; message text and credit copied to screen memory; 3,037 ROM bytes still unclassified.
- **Bug found and fixed in my tool during the step:** the RAM display list was first decoded from a wrong, page-aligned guess and gave nonsense; switching to exact copy-loop base addresses fixed it (T-041).
- **Files affected:** Created `tools/memory_map.py`, `docs/memory-map.md`, this report. Updated findings, test log, glossary, inventory, progress. Local only: `analysis/step14/`.
- **Verification:** T-039 to T-043.
- **Results:** Passed for the reached code. Buffer and sprite-memory roles are labelled hypotheses where not directly shown.
- **Outstanding issues:** 25 unclassified ROM regions; roles of several RAM areas; no dynamic confirmation yet; ROM revision; SHA-1 external matches.
- **Phase II (Stages 11-20) is now complete.** Proposed next phase: Phase III (Stages 21-30), static analysis and disassembly.
- **Proposed next step:** Step 15 (Stages 21-23): load the ROM into the analysis tooling with the correct two-chip layout, and produce the initial map of code regions versus data regions as a reusable machine-readable file (local, derived).
