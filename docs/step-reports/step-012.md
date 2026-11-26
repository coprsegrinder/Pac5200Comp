# Step 12 report: Toolchain identification (Stage 17)

- **Step completed:** Looked for evidence of how the program was built; documented style and implications.
- **Approach:** `tools/toolchain_clues.py` (strings, padding, addressing habits, idioms, alignment); screen-code word search; reference scan; one web search on the credit text.
- **Findings:** F-050 to F-058; see `docs/toolchain-clues.md`. The toolchain cannot be identified from the ROM. Style: hand-written-looking assembly, zero-page forms used consistently, long-branch idioms. A hidden credit "BY JAMES ANDREASEN" exists and is read by reached code.
- **Files affected:** Created `tools/toolchain_clues.py`, `docs/toolchain-clues.md`, this report. Updated findings, test log, glossary, inventory, progress. Local only: `analysis/step12/`.
- **Verification:** T-030 to T-033.
- **Results:** Passed. Conclusions about assembler/tool are explicitly "not determinable"; style claims are labelled hypotheses.
- **Outstanding issues:** Purpose of the 725-byte zero block; whether unreached code relocates to RAM; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 13 (Stages 18 and 19): library/dependency analysis and entry point / execution metadata: confirm there are no linked libraries, catalogue the entry points and vectors (including the interrupt handlers).
