# Step 55 report: play-test, measurements and the remaining differences (Stages 81-83)

- **Step completed:** Measured the program (frame pacing, sound latency), made the sound the clock of the frames, looked for undefined behaviour with a trapping build and 450,000 frames of random play, added the second player's stick, and wrote the checklist and the list of what still differs (`docs/play-test.md`).
- **Results:** 59.99 frames a second, 1.75 ms a frame, sound latency about 45 ms with no underruns (F-412); no undefined behaviour in 18 tests and three random players of 150,000 frames each (F-413); the second player follows the first stick or I J K L (F-414).
- **Decisions for you:** D1 RANDOM (leave or a cycle model of every pass), D2 the firmware's attract-mode colour rotation (add or leave), D3 the sound waveform (compare with a hand recording from Altirra or leave), D6/D7 a CRT filter and conveniences (which, if any).
- **Not done:** I could not play the game by hand; the checklist in `docs/play-test.md` is for you to run.
- **Files affected:** `src/port/app/main.cpp` (pacing, `--stats`, `--fuzz`, second stick), `src/port/hw/include/pm/hw/controls.hpp`, `src/port/hw/src/video.cpp` (one cast), `CMakeLists.txt` and `CMakePresets.json` (`gcc-ubsan`), `tests/test_machine.cpp`, docs.
- **Proposed next step:** Step 56: act on your decisions (D2, D3, D6, D7 are small; D1 would be a large step of its own) and capture a two-player game from Altirra to compare (D9).
