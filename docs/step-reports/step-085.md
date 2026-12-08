# Step 85 report: closing the project

- **Decisions (yours):** the release stays local; the old history bundle is kept; testing on one computer and the pads at hand is accepted as a limit; the local copies of what GitHub holds are deleted.
- **Approach:** bring the status documents to their closing state; commit and push; make and verify a last archive; check that GitHub gives the same files; then delete the local copies.
- **Files affected:** `README.md`, `docs/{known-issues,building,progress}.md`, `docs/decisions/ADR-0013-repository-and-release.md`.
- **Open at closing:** K-002, K-004, K-006 to K-009, K-011 and the differences of `known-issues.md` section 2.
- **Verification:** the results of the last archive and of the comparison with GitHub are made after this commit and are given with the report to you.
- **Your check:** look over the repository's front page and `docs/known-issues.md`; then approve.
- **Results (made after the closing commit):** the last archive (`pacman5200-2026-12-08-d0d6a1f`) verified, 13,454 files; GitHub, the project folder and the restored copy at the same commit, 437 tracked files equal; the restored copy built and passed 67 of 67 tests. Then the local copies, `.git` included, were deleted.
- **Approved:** 2026-12-09.
