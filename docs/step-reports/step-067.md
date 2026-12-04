# Step 67 report: the light bar

- **Step completed:** the light bar of a DualShock 4 or DualSense follows the game; Light Bar Off / Light / Heavy on the Controls page, saved. Your decisions: default Heavy, the waiting player's light dark.
- **Approach:** the colour is computed in `haptics.hpp` with the rumble; the game is only read. Colours as in your Atari 8-bit port.
- **Files affected:** `src/port/app/{haptics.hpp,main.cpp,menu.hpp,settings.hpp,CMakeLists.txt}`; `tests/{test_haptics.cpp,test_menu.cpp,test_settings.cpp,app_settings_check.cmake}`; `docs/{light-bar (new),saved-settings,controls-page,platform-program,findings-log,test-log,glossary,progress}.md`.
- **Verification:** unit tests, program tests with virtual pads, ten hand mutations (six, then four for the later changes), pictures, `build_port.py`, the reconstruction check (T-426 to T-435).
- **Results:** gcc-debug, gcc-release, clang-debug 49 of 49; clang-release 49 of 49 in three repeat runs after one run with an unexplained failure of `app_menu_graphics` (no output; not reproduced in 60 single runs); `app_settings` also failed once in clang-release, in an earlier run, cause not captured; format, RAM layout, module layers pass; reconstruction byte-identical.
- **Outstanding issues:** none (see the changes after your test, below).
- **Manual test (about 10 minutes), with a DualSense and, if you can, a DualShock 4:**
  1. Title screen: the light is yellow. Open the menu: dim yellow. Controls reads LIGHT BAR: < HEAVY >.
  2. Play: eat a power pellet (blue), eat a blue ghost (white flash), get caught (red, fading back to yellow).
  3. Press P: dim yellow.
  4. Set Light, then Off: the pad changes at once. Restart the game: the choice is kept.
  5. Two PlayStation pads, two-player game: only the player in turn is lit.
  6. Quit: the light is left dim blue (Windows or the driver may change it afterwards).
  7. Try USB and, if you use it, Bluetooth.
- **Changes after your test (2026-12-04):**
  - The red of a death is held before it fades (it was not seen as red on a DualSense).
  - A DualSense rumbles at full strength through the program's own report; if the program is killed while it rumbles, the motor may stay on (`docs/vibration.md`).
  - Whoever presses START is player 1.
  - The temporary pad trace used for fault finding (`PM_PAD_TRACE`) is removed.
- **Result:** you tested and asked for the step to be finished (2026-12-04): approved.
- **Next step proposed:** Step 68, achievements part 1 (the list and the detection).
