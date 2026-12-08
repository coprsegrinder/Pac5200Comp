# Step 81 report: the private repository (Phase XIII)

- **Step completed:** the project is in the private repository `coprsegrinder/Pac5200Comp`, with no ROM byte or picture of the game in any commit.
- **Approach:** search every file of every commit before pushing; back up the history to a bundle; rewrite it; search again; push.
- **Files affected:** new `tools/check_publish.py`, `docs/decisions/ADR-0013-repository-and-release.md`; redactions in the history of the test log, the findings log, `state-and-algorithms.md`, `gamealgo.py`, `interface.py`; commit names in two documents; `README.md`, `docs/{README,source-guide,known-issues,findings-log,test-log,progress}.md`.
- **Verification:** T-507 to T-509; F-518.
- **Limits:** the search finds runs of 12 bytes or more, as bytes or as numbers in text; shorter quotations, other encodings and pictures are not found. The program's code was not changed, so its tests were not run again.
- **Your check:** open the repository on GitHub and look it over; then approve.
- **Proposed next step:** Step 82, the program reads `5200.rom` when it starts (K-001).
