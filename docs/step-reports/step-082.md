# Step 82 report: the firmware is read when the program starts

- **Step completed:** the program holds no byte of the cartridge or the firmware. It reads `5200.rom` from the folder of the cartridge image (or from `--firmware`), accepts only the known file, and says so in a message box when it is missing or wrong (K-001 closed, ADR-0013).
- **Approach:** record pictures of the old program; remove the build-time embedding; load and check the file at start; compare; search the program for ROM bytes.
- **Files affected:** removed `cmake/GenConsoleFont.cmake` and `console_font.hpp`; `main.cpp`, `machine.{hpp,cpp}`, `rom.{hpp,cpp}`, the CMake files, `test_video.cpp`, `build_port.py`, `make_release.py` (now searches the program for ROM bytes; the package text asks for both files), `check_docs.py`; the documents that described the embedding; two wrong comments in `player.cpp`.
- **Verification:** T-510 to T-516; F-520.
- **Found on the way:** four mutations had gone stale and were repaired (F-520). The full mutation run was not repeated after the repair; the four were run by themselves.
- **Limits:** only the 4-port console's firmware of the recorded SHA-256 is accepted. The message box was seen to appear, its text was checked only on the console.
- **Your check:** start `pacman5200.exe` in the main folder; then rename `5200.rom`, start it again to see the message, and rename it back. Then approve.
- **Proposed next step:** Step 83, the release: commit-stamped package and archive made anew; publishing it only with your explicit approval, after the open points of `known-issues.md` (K-003).
- **Added at approval:** `README.md` and the package's `README.txt` say which `5200.rom` is needed (size, MD5, SHA-256) and that it must be the user's own dump or lawfully obtained. No download link is given: the file is Atari's firmware (F-019, F-020).
- **Approved:** 2026-12-08.
