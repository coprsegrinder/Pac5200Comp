# ADR-0001: Copyright and repository content policy

- **Status:** Accepted (user decision, 2026-11-26)
- **Context:** The ROM is copyrighted. A disassembly and extracted graphics/sound are derived from it.
- **Decision:**
  1. The ROM is never committed. Git-ignored (`original/`, `*.a52`, `*.rom`, ...).
  2. Disassembly source, analysis output, and extracted assets are **not** committed. They exist locally only
     (`analysis/`, `src/reconstruction/`, `assets/`).
  3. After a release exists, the repository will provide a **tool that builds the disassembly/assets from a
     user-supplied ROM**. The ROM is not distributed.
  4. The repository stays private; no visibility change or release without explicit approval.
- **Consequences:** Reproducibility depends on tools + docs + ROM checksum, not on committed derived files.
  Tools must be deterministic, and verified by hash of their output.
- **Open point (to raise later):** The portable reimplementation (`src/port/`) is tracked for now. If it embeds
  tables copied from the ROM, those must be generated from the ROM by the tool instead. To be decided at Stage 71.
- **Update (Step 37):** the open point is proposed to be resolved by ADR-0006 decision 6: `src/port/` contains no ROM-derived byte; the core reads tables, fonts, maze, shapes, texts and music from the user's own ROM at run time. Accepted with the approval of Step 37 (2026-11-30).
- **Update (after Step 81, user decision, 2026-12-08):** the front page shows screenshots of the running program (`docs/images/`: start screen, pause menu, two of gameplay). This is an exception to the keeping of pictures of the game local, for these pictures only; extracted graphics, ROM bytes and disassembly stay local. Look at it again before the repository is ever made public.
