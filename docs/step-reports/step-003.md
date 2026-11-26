# Step 3 report: File inventory (Stage 6)

- **Step completed:** Catalogued all project files with name, format, size, location, role.
- **Approach:** Walked the folder with a script (excluding `.git`) to list files, sizes and hashes; wrote `docs/file-inventory.md`.
- **Findings:** Only two original materials exist (ROM, methodology text). No supporting materials, duplicates or other ROM revisions.
  `Decompilation steps.txt` is ASCII, LF endings, 349 lines. Its SHA-256 is recorded.
- **Files affected:** Created `docs/file-inventory.md`, this report. Updated `docs/progress.md`.
- **Verification:** Script confirmed every on-disk file is covered by the inventory and the recorded hashes/sizes match.
- **Results:** Passed: no file missing from the inventory; both original files match recorded size and SHA-256.
- **Outstanding issues:** None new.
- **Proposed next step:** Step 4 (Stages 8 and 5): dependency/duplicate check and supporting-material survey.
