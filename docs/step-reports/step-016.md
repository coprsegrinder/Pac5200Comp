# Step 16 report: Data region identification and code entry points (Stages 24 and 25)

- **Step completed:** Classified ROM data by how the code uses it and catalogued all code entry points and the call graph.
- **Approach:** `tools/data_usage.py` (usage classes), reading the start-up code with `da65`, `tools/decode_streams.py` (the two decompressors), `tools/subroutines.py` (roots, subroutines, call graph); region database extended in `tools/build_regions.py`.
- **Findings:** F-082 to F-090; see `docs/data-classification.md` and `docs/code-entry-points.md`. Main discovery: the start-up code decompresses three ROM streams (dictionary and run-length schemes) into RAM, which explains the 902-byte unclassified block, the `$0800` screen master copy and the `$3000` font. The ROM font area is shared with a 59-record POKEY sound table.
- **Revisions of earlier statements:** F-090 (the "not understood" status of the pre-entry block; font area size; roles of `$0800` and `$3000`). Earlier log rows are kept unchanged.
- **Files affected:** Created `tools/data_usage.py`, `tools/decode_streams.py`, `tools/subroutines.py`, `docs/data-classification.md`, `docs/code-entry-points.md`, this report. Updated `tools/build_regions.py`, `docs/memory-map.md`, `docs/regions-and-code-data-map.md`, findings, test log, glossary, inventory, progress. Local only: `analysis/step16/`, `analysis/db/`.
- **Verification:** T-051 to T-056.
- **Results:** Passed.
- **Outstanding issues:** Exact table extents; 166-byte block `0x1701-0x17A6` and 3 bytes `4A 4A 48`; dynamic confirmation of fonts and buffers; roles of large routines; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 17 (Stages 26 and 27): configure the disassembler for the two-chip layout, and produce the first complete disassembly (per chip, with reached code and data regions as in the database) that re-assembles to the exact original bytes: the first bit-exact milestone.
