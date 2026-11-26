# Step 2 report: ROM integrity verification (Stage 7)

- **Step completed:** Re-hashed the ROM, confirmed size, compared with public databases, created a repeatable verification tool.
- **Approach:** Hashes computed with PowerShell and, independently, Python (`hashlib`, `zlib`). The CRC32 was searched in
  public sources; the MAME hash list was downloaded (a public CC0 text file; no project details were sent) and searched.
- **Findings:** F-006 to F-012 in `docs/findings-log.md`. Key point: CRC32 `8873EF51` matches the database entry
  "Pacman (Atari) (U)" (1982, Atari), not the flagged bad-address-line variant. SHA-1/SHA-256 have no external match.
- **Files affected:** Created `tools/verify_rom.py`, this report. Updated `docs/findings-log.md`, `docs/progress.md`,
  `docs/step-reports/step-001.md` (full text). The ROM was not modified.
- **Verification:** `tools/verify_rom.py` passes on the ROM (exit 0). Negative test: a copy with one changed byte fails on
  crc32/md5/sha1/sha256 (exit 1), proving the tool detects changes. Both tools agree on all hashes.
- **Results:** Passed, with the limitation that the external match is CRC32-only.
- **Outstanding issues:** SHA-1 not matched against a No-Intro DAT. Revision of the ROM unknown (F-012).
- **Proposed next step:** Step 3 (Stage 6): create the file inventory document.
