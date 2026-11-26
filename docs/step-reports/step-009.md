# Step 9 report: File format and cartridge layout analysis (Stages 11 and 12)

- **Step completed:** Determined the file format, the cartridge header, and how the image maps into CPU memory.
- **Approach:** Byte analysis (`tools/analyze_rom_layout.py`), cc65 documentation from the local install, Altirra debugger memory dumps, and static reading of the user-supplied firmware (da65 on two small address ranges; output kept local in `analysis/step9/`).
- **Findings:** F-027 to F-033; details in `docs/rom-layout.md`. Key: the 16 KB image is two 8 KB chips (mirrored), the header sits in the last 24 bytes, entry `$8386` = file `0x2386`.
- **Files affected:** Created `tools/analyze_rom_layout.py`, `docs/rom-layout.md`, this report. Updated findings, test log, inventory, progress, glossary. Local only: `analysis/step9/`.
- **Verification:** T-016 (tool, all checks pass), T-017 (tool rejects the firmware file), T-018 (emulator dumps match file offsets), T-019 (firmware reads the header locations), T-020 (ROM regression and cc65 self-test).
- **Results:** Passed. The mapping rests on emulator and firmware evidence, not a hardware manual (stated in all documents).
- **Outstanding issues:** Zero-run purpose; whether the game depends on the mirroring; ROM revision; SHA-1 external matches.
- **Proposed next step:** Step 10 (Stages 13 and 14): identify the CPU and its instruction set from the code itself.
