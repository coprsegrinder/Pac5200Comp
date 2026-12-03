# Step 65 report: the gamepads completed

- **Step completed:** the pads have PAUSE, RESET, `*` and `#` (your layout), a second pad is player 2, pads can be plugged in and out while the program runs, and what is held as the menu closes does not reach the game.
- **Approach:** the rules are in `src/port/app/pads.hpp` (no SDL); `main.cpp` turns SDL's events into them. The digits 0-9 are left off the pad (the game does not act on them).
- **Files affected:** `src/port/app/{pads.hpp (new),main.cpp,controls.hpp,menu.hpp,CMakeLists.txt}`; `tests/{test_pads.cpp (new),test_controls.cpp,CMakeLists.txt}`; `docs/{controls-page,platform-program,findings-log,test-log,glossary,progress}.md`.
- **Verification:** `test_pads`, `test_controls`, `app_pads_*` with SDL's virtual pads, twelve hand mutations, pictures, the whole `build_port.py` and the reconstruction check.
- **Results:** all pass: 41 of 41 tests in each of gcc-debug, gcc-release, clang-debug and clang-release; format (89 files), RAM layout and module layers pass; the reconstruction is byte-identical; 12 of 12 hand mutations detected.
- **Outstanding issues:** none (see the changes after your test, below).
- **Manual test (about 10 minutes), with each of your pads:**
  1. Start `pacman5200.exe`, then plug the pad in. Press View/Share/Create, open Controls: the page names your pad.
  2. On the title screen: LB/L1 switches 1 or 2 players, RB/R1 changes the level, Menu/Options starts.
  3. In play: X/Square pauses and resumes. Hold Y/Triangle: after one second the game resets; a short press does nothing.
  4. Open the menu, hold the stick in a direction, close the menu with B/Circle: Pac-Man does not turn until you let go and push again.
  5. Unplug the pad and plug it back: it works again.
  6. With two pads: start a two-player game; the second pad moves player 2.
  7. For the DualSense and DualShock 4, try USB and, if you use it, Bluetooth.
- **Changes after your test (2026-12-03; it passed):**
  - With two pads, player 2 is moved only by pad 2 (and I J K L); pad 1 also moved them before.
  - The Controls page swaps the two pads and says which player the pad pressed last is.
  - Unplugging a pad while a game is running opens the pause menu (it did not pause before).
- **Manual test of the changes (about 3 minutes):** connect two pads; Controls: press a button on each and read the line under the title; choose SWAP PLAYER 1 AND 2 PADS, resume, check that the pads have changed players; in a game, unplug a pad: the menu opens.
- **Next step proposed:** Step 66, rumble and the Vibration setting.
