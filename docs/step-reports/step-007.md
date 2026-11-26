# Step 7 report: Firmware record and cc65 installation (Stage 10, part 2)

- **Step completed:** Recorded the user-supplied firmware file; recorded tooling decisions (ADR-0003); installed and verified cc65.
- **Approach:** Firmware hashed (read-only) and checked against public sources; cc65 downloaded from the project's
  SourceForge snapshot link, SHA-256 recorded, zip checked for unsafe paths, extracted to a new git-ignored folder,
  tested with a self-test script.
- **Findings:** F-019, F-020. cc65 `V2.19 - Git 2fa92f9`, zlib licence (GitHub licence record), includes an Atari 5200 config.
- **Files affected:** Created `docs/tooling.md`, `docs/decisions/ADR-0003-tooling-and-firmware.md`, `tools/selftest_cc65.py`, this report; updated `.gitignore`,
  ADR-0001, findings log, inventory, progress, test log. Installed (untracked) `tools/external/cc65/`. ROM and firmware untouched.
- **Verification:** Self-test passes (T-009); firmware ignored by git and not tracked (T-007); ROM fingerprint passes (T-008).
- **Results:** Passed. Firmware CRC32/MD5 match published values for the original 4-port BIOS; its SHA-1 has no external confirmation.
- **Outstanding issues:** cc65 is a snapshot build; its zip contains no licence file. Altirra not yet installed. Header format, SHA-1s, ROM revision still open.
- **Proposed next step:** Step 8: download, verify and install Altirra; configure it with the 5200 firmware; confirm the ROM starts.
