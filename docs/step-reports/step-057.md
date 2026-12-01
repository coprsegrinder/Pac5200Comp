# Step 57 report: the two-player game against Altirra (D9)

- **Step completed:** Captured a two-player game from Altirra (`*` on the title menu at frame 400, START at 700, centred stick, 2,600 frames) and compared the machine with it frame by frame.
- **Results:** 2,328 frames equal in all eight ranges of RAM, from the start to frame 2,600, including player 1 losing his last life at frame 1,868 and player 2's game (F-428). The core needed no change for the second player. Every key now goes through the timing shadow like START (F-429); a key frame starts no pass.
- **Mistake caught:** the first capture silently had no key (Altirra rejects `@t10`; only `@t0`-`@t9` exist) and was a copy of the one-player run; the comparison failed at the key frame and showed it.
- **Decisions for you:** none.
- **Not done:** player 2 with a second stick (the capture has no second controller) and the pause key were not compared; the Modernization section is next.
- **Files affected:** `src/port/hw/src/machine.cpp`, `tests/test_machine.cpp`, `tools/{capture_frames,capture_timing}.py`, docs.
- **Proposed next step:** Step 58, the Modernization section (D6 CRT filter, D7 fullscreen, settings, recording): tell me which you want.
