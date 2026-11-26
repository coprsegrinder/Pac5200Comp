# ADR-0003: Tooling choices and console firmware

- **Status:** Accepted (user, 2026-11-26)
- **Decisions:**
  1. Assembler/linker/disassembler: **cc65** suite (ca65, ld65, da65).
  2. Analysis: **own Python tooling**, cross-checked against da65. Ghidra not installed for now.
  3. First emulator: **Altirra**. MAME may be added later for scripted tracing (needs user approval of any extra downloads).
  4. Third-party binaries live in `tools/external/` (git-ignored). Exact versions, URLs and SHA-256 are recorded in `docs/tooling.md`.
  5. **Console firmware:** the user supplied `5200.rom` (2,048 bytes) in the project root. It is copyrighted: treated like the game ROM
     (local only, git-ignored via `*.rom`, never committed or uploaded). Alongside it the user's own project policy (ADR-0001) applies.
- **Reasoning:** see `docs/tooling-assessment.md`.
- **Consequence:** Firmware-dependent results can be checked against the real firmware, not only a replacement.
