# Step 17 report: Disassembler configuration and initial disassembly (Stages 26 and 27)

- **Step completed:** Configured the disassembly and generated the complete initial source; the source reassembles to the exact original ROM.
- **Approach:** `tools/gen_disasm.py` (region database -> ca65 source and ld65 configuration); `tools/build_reconstruction.py` (generate, assemble, link, compare).
- **Findings:** F-091 to F-097; see `docs/disassembly.md` and ADR-0004. **Bit-exact: SHA-256 equal to the original.** A refinement of the memory model: the program addresses the image linearly at `$6000-$9FFF`, never through the hardware aliases (F-097).
- **Decision for the user to note (ADR-0004):** the reconstruction uses the program's own addresses (`$6000-$9FFF`) rather than the `$4000`-based addresses of my earlier documents; earlier documents stay valid with a simple rule (first-8-KB addresses `$4000-$5FFF` + `$2000`).
- **Files affected:** Created `tools/gen_disasm.py`, `tools/build_reconstruction.py`, `docs/disassembly.md`, `docs/decisions/ADR-0004-reconstruction-source-conventions.md`, this report. Updated `docs/conventions.md`, `docs/rom-layout.md`, findings, test log, glossary, inventory, progress. Local only (git-ignored): `src/reconstruction/pacman.s`, `pacman.cfg`, `build/`.
- **Verification:** T-057 to T-062.
- **Results:** Passed. Limitation recorded (F-095): the gate does not prove the code/data split.
- **Outstanding issues:** Boundary and split verification (Stage 28/29); annotation (Stage 30); ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 18 (Stages 28 and 29): instruction boundary verification (independent re-decoding, branch-target and operand checks, edge cases) and code/data separation refinement: classify the remaining 1,891 unclassified bytes as far as the evidence allows and set exact table boundaries where loop bounds are known.
