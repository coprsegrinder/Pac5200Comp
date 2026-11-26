# Step 19 report: Disassembly annotation (Stage 30); completes Phase III

- **Step completed:** Added inferred names and generated comments to the reconstructed source; the bit-exact gate still passes.
- **Approach:** `tools/annotations.py` (name tables, register-constant decoders), `tools/gen_disasm.py` (symbolic operands, structured data, `#<`/`#>` immediates, symbol table output); ADR-0005 (policy: every name inferred, evidence required).
- **Findings:** F-107 to F-111; see `docs/annotation.md` and `docs/symbols.md` (107 entries). Hardware operands fully named; 91% of absolute RAM operands named; zero-page game variables mostly unnamed on purpose.
- **Files affected:** Created `tools/annotations.py`, `docs/annotation.md`, `docs/symbols.md`, `docs/decisions/ADR-0005-naming-and-annotation-policy.md`, this report. Updated `tools/gen_disasm.py`, `docs/disassembly.md`, findings, test log, glossary, inventory, progress. Local only: generated source.
- **Verification:** T-070 to T-075.
- **Results:** Passed.
- **Outstanding issues:** 662 numeric zero-page uses; unnamed subroutines; ROM revision; SHA-1 external matches.
- **Phase III (Stages 21-30) is complete.** Proposed next phase: Phase IV (control flow and function reconstruction, Stages 31-40).
- **Proposed next step:** Step 20 (Stages 31-33): branch identification, jump destination resolution and control-flow graph generation: a machine-readable control-flow graph (basic blocks and edges) for all 3,369 instructions, with checks (every block reachable, edges consistent with the verifier), and a report on its structure.
