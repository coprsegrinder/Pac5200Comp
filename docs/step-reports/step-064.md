# Step 64 report: the Controls page

- **Step completed:** Controls is its own item of the pause menu (your decision) and shows the keys or buttons of the device used last, with icons the program draws: keyboard, Xbox pad, DualShock 4, DualSense (another pad: GAMEPAD, Xbox layout). Left/Right show the other devices. Help keeps the tips only.
- **Approach:** the font and canvas moved to `canvas.hpp`; `controls.hpp` holds the device kinds, one table of rows per device (`rows_for`) and the icon drawing (key caps, pills, round buttons, PlayStation symbols, D-pad, stick); `menu.hpp` has the new item and page; `main.cpp` sets the device in use from the last key, pad button or pushed stick, and names the pad's kind by `SDL_GameControllerGetType`. Test aids: `--device`, `--push PAD_*`.
- **Files affected:** `src/port/app/{canvas,controls,menu}.hpp`, `main.cpp`, `CMakeLists.txt`; `tests/test_controls.cpp` (new), `test_menu.cpp`, `tests/CMakeLists.txt`; `docs/controls-page.md`, the logs, progress, glossary.
- **Verification:** `test_menu` and `test_controls`, four program tests, nine hand mutations (all detected), pictures of the four pages looked at, the whole `build_port.py` and the reconstruction check.
- **Results:** see the commit (all pass).
- **Outstanding issues:** none open for this step. Limit: the type of a real pad was not seen by a program here; it is your test below.
- **Manual test for you (5 minutes):**
  1. Start `pacman5200.exe`, press **Escape**, go **Down three times** to **Controls**, **Enter**. You should see the keyboard's keys on key caps, and "THE DEVICE IN USE NOW".
  2. Press **Right** three times: Xbox pad, DualShock 4, DualSense, then Left to go back; each says "NOT IN USE" until it is the one you use.
  3. Help (the item below Controls) is one page of tips.
  4. If you have a pad: plug it in before starting, press a button on it (Back opens the menu), open Controls: it should name your pad (Xbox, DualShock 4, DualSense) and say it is in use; press a key on the keyboard and open the page again: the keyboard. Tell me what name it shows for your pad.
  5. Press Enter during play to restart the game: Pac-Man and the ghosts should be there (the fix of the earlier report).
- **Next step proposed:** Step 65, the pad completed: the whole 5200 keypad on a pad, a second pad as player 2, plugging in and out, a held button not reaching the game. I will ask which pads you have.
