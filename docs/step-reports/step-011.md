# Step 11 report: Operating environment and hardware dependencies (Stages 15 and 16)

- **Step completed:** Documented what the game expects from the console: start-up chain, interrupts, memory map, hardware registers used.
- **Approach:** Built `tools/hardware_usage.py` on the Step 10 tracer, using cc65 header register names; read the game's start-up code with `da65`; examined the firmware's use of shared RAM.
- **Findings:** F-042 to F-049; see `docs/hardware-dependencies.md`. Notable: bare-metal cartridge; relies on the firmware only for boot and interrupt dispatch (as far as seen); installs `VVBLKD`/`VKEYPD`/`VDSLST` handlers; uses GTIA/ANTIC/POKEY registers; scan-line-timing and hardware-RNG dependent; no direct controller reads.
- **Correction made:** my Step 10 handler-finding rule missed `$85D1` (stored via `LDY/STY`, `LDX/STX`). Rule extended; Step 10 numbers revised (F-049, `docs/cpu-and-instruction-set.md`). Earlier log rows are kept unchanged.
- **Files affected:** Created `tools/hardware_usage.py`, `docs/hardware-dependencies.md`, this report. Updated `tools/trace_opcodes.py`, findings, test log, glossary, inventory, progress, `docs/cpu-and-instruction-set.md`. Local only: `analysis/step11/`.
- **Verification:** T-026 to T-029.
- **Results:** Passed for the reached code; conclusions about firmware services and input are open questions (stated as such).
- **Outstanding issues:** How controller input and shadow values reach the game; unreached code's hardware use; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 12 (Stage 17): identify the assembler/toolchain/development style used for the original program (patterns, conventions) so the reconstruction can follow it.
