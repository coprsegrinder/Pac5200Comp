# Step 61 report: the settings file

- **Step completed:** the display mode and the FPS option are remembered in `save/settings.ini` next to the program.
- **Approach:** a small portable module (`src/port/app/settings.hpp`: parse, format, write through a temporary file, a write probe), read before the window is made and written when the menu or F11 changes a setting; the command line wins. Your decision: if the folder cannot be written the game plays without saving and tells you (notice over the picture, a line on the Graphics page, a console message).
- **Files affected:** new `src/port/app/settings.hpp`, `tests/test_settings.cpp`, `tests/app_settings_check.cmake`, `docs/saved-settings.md`; changed `src/port/app/main.cpp`, `menu.hpp`, `src/port/app/CMakeLists.txt`, `tests/CMakeLists.txt`, `.gitignore` (`save/`), the logs and the progress table.
- **Verification:** 6 unit tests; the real program with a file (read, command line wins, written on a change, damaged file, unwritable folder, `--no-settings`); two pictures of the notice; four of five hand mutations detected (the fifth was dead code and was removed); the whole `build_port.py` and the reconstruction check.
- **Results:** all pass (see the commit).
- **Outstanding issues:** none. The mutation tool covers only the core and hardware trees, so the settings module was mutation-checked by hand.
- **Manual test for you (2 minutes):**
  1. Start `pacman5200.exe`, press Escape, choose Graphics Options, press Enter on "FPS" so it says NATIVE, then Escape twice and close the game.
  2. Start it again: Graphics Options should still say FPS NATIVE.
  3. Optional: change DISPLAY to WINDOWED, close, start again: it should open in a window.
  4. To go back to the defaults delete the folder `save` next to the program.
  Tell me whether it remembered both settings.
- **Next step proposed:** Step 62, the Sound page, part 1: master volume and mute.
