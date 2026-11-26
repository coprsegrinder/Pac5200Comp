# Step 20 report: Branches, jump destinations and the control-flow graph (Stages 31-33)

- **Step completed:** Classified every control transfer, resolved all destinations and built a verified control-flow graph.
- **Approach:** `tools/build_cfg.py`: basic blocks and typed edges for the 12 code regions, routines from roots and call targets, dominator analysis, and a seven-check verifier with an independent reachability test.
- **Findings:** F-112 to F-120; see `docs/control-flow.md`. Control flow is completely static (no indirect or computed jumps); 1,070 blocks, all reachable; 86 routines; 230 shared blocks; 9 families of overlapping routines; 149 natural loops; 6 irreducible edges in 5 routines.
- **Files affected:** Created `tools/build_cfg.py`, `docs/control-flow.md`, this report. Updated findings, test log, glossary, inventory, progress. Local only: `analysis/db/cfg.json`, `cfg_blocks.csv`, `cfg_edges.csv`, `analysis/step20/`.
- **Verification:** T-076 to T-081; bit-exact gate passes.
- **Results:** Passed.
- **Outstanding issues:** Interrupt scheduling is not modelled; routine boundaries approximate where routines overlap (Stage 35); ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 21 (Stages 34 and 35): loop identification (natural loops, nesting, exit conditions, counted loops versus waits and retries) and function boundary identification (resolve the overlapping routine bodies into functions with entries, shared tails and exits).
