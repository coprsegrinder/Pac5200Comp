# Step 83 report: the release, made and not published

- **Step completed:** `release/pacman5200-1.0.0` (folder and zip) and `archive/pacman5200-2026-12-08-1437304` are made from commit 1437304. Nothing is published.
- **Approach:** the whole check with mutations; the package; the archive; restore the archive elsewhere, build and test it with its own compiler.
- **Files affected:** `tools/build_port.py` (repair), `tests/app_settings_check.cmake`, `docs/{known-issues,findings-log,test-log,progress}.md`.
- **Verification:** T-517 to T-522; F-521, F-522.
- **Wrong in Step 82:** its commit held a `build_port.py` that did not load (F-521); the report's statement that the four mutations were repaired was not true of the committed file.
- **Open:** one unexplained test failure (K-011). Before publishing: what a release may contain (K-003), and a try on another machine (K-002).
- **Your check:** unpack the zip, put `Pac-Man.a52` and `5200.rom` in it, play; read its `README.txt`. Then approve.
- **Approved:** 2026-12-08. At the approval the older archive (`7530d90`) was deleted, as you asked.
