# Step 13 report: Libraries, dependencies, entry points and execution metadata (Stages 18 and 19)

- **Step completed:** Confirmed there are no linked libraries; catalogued entry points, vectors and the firmware services the game depends on.
- **Approach:** `tools/entry_points.py`; static reading of the firmware's reset, NMI, IRQ, vertical-blank and keyboard code (kept local); one dynamic check with an Altirra breakpoint at the game's first vertical-blank call.
- **Findings:** F-059 to F-069; see `docs/entry-points-and-dependencies.md`. Notable: the firmware's per-frame routine does the display/colour shadow copying and reads the controller pots into `$11-$18` before calling the game; keyboard input arrives via `VKEYPD` with a translated key in A; the boot banner lasts about 255 frames.
- **Files affected:** Created `tools/entry_points.py`, `docs/entry-points-and-dependencies.md`, this report. Updated `tools/trace_opcodes.py` (vector-pair output), `docs/hardware-dependencies.md` (open questions from Step 11 resolved), findings, test log, glossary, inventory, progress. Local only: `analysis/step13/`, one capture in `analysis/evidence/`.
- **Verification:** T-034 to T-038. T-037 is **inconclusive**: a breakpoint at the game entry did not trigger (F-069).
- **Results:** Passed except for the inconclusive entry-state observation, which is recorded openly.
- **Outstanding issues:** Entry state not observed; keyboard table; names of internal subroutines; unreached code; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 14 (Stage 20): memory layout reconstruction: a complete map of RAM and ROM use (zero page variables, display lists, character sets, player/missile memory, screen RAM, stack) from the traced code and the firmware.
