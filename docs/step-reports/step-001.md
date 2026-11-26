# Step 1 report: Workspace skeleton and baseline documentation

- **Step completed:** Created folder structure, `.gitignore`, baseline documents, initialised git (Stage 9, partial).
- **Approach:** Folders from the approved layout; ignore rules enforce ADR-0001; docs written from the approved assessment.
- **Findings:** Git identity on the machine (`mariqtereza-del`) differed from the GitHub login (`coprsegrinder`).
- **Files affected:** `.gitignore`, `README.md`, `docs/00-project-plan.md`, `docs/progress.md`, `docs/findings-log.md`,
  `docs/decisions/ADR-0001..0002`, `docs/step-reports/step-001.md`, placeholder files, empty folders.
  The ROM and `Decompilation steps.txt` were not modified or moved.
- **Verification:** ROM SHA-256 unchanged; `git check-ignore` confirms ROM and derived-material folders are ignored;
  0 `.a52` files in the git index (16 files tracked); clean working tree after commit.
- **Results:** Passed.
- **Documentation:** ADR-0001, ADR-0002, findings F-001..F-005.
- **Outstanding issues (resolved afterwards):** Identity set to `coprsegrinder` (GitHub no-reply address), repo-local; commit re-authored.
- **Proposed next step:** Step 2, integrity verification.
