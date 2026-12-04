# Step 66 report: vibration

- **Step completed:** the pads rumble for a power pellet, a ghost eaten, Pac-Man caught, the extra life and a cleared board; Vibration Off / Light / Heavy on the Controls page, saved. Your decisions: Controls page, default Heavy; after your test, only the pad of the player in turn rumbles (at first both did).
- **Approach:** `haptics.hpp` finds the events in a snapshot of the game taken after each frame; the game is only read. Strengths as in your Atari 8-bit port.
- **Also:** test runs now ignore real pads (a connected DualSense had been taken by the tests, and was probably buzzed once).
- **Files affected:** `src/port/app/{haptics.hpp (new),main.cpp,menu.hpp,settings.hpp,CMakeLists.txt}`; `tests/{test_haptics.cpp (new),test_menu.cpp,test_settings.cpp,app_settings_check.cmake,CMakeLists.txt}`; `docs/{vibration (new),saved-settings,controls-page,platform-program,findings-log,test-log,glossary,progress}.md`.
- **Verification:** unit tests, program tests with virtual pads, six hand mutations, pictures, the whole `build_port.py`, the reconstruction check.
- **Outstanding issues:** only your test with real pads.
- **Manual test (about 10 minutes), with each of your pads:**
  1. Open the menu, Controls: the line under the list reads VIBRATION: < HEAVY >.
  2. Start a game. Eat a power pellet (short buzz), eat a blue ghost (stronger), let a ghost catch you (long). Reach 10,000 points (extra life) and clear a board if you can.
  3. While a buzz runs, open the menu, or press P: the motors stop at once.
  4. Set Light, then Off, and compare. Close the game and start it again: the choice is kept.
  5. With two pads, in a two-player game: only the pad of the player whose turn it is rumbles.
  6. For the DualSense or DualShock 4, try USB and, if you use it, Bluetooth.
- **Next step proposed:** Step 67, the light bar and the Light Bar setting.
