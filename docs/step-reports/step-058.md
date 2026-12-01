# Step 58 report: the pause menu and the display

- **Step completed:** Escape opens a pause menu (Resume, Graphics Options, Help, Exit Game); the first Graphics option is Borderless Fullscreen / Windowed (default borderless fullscreen, scaled to the desktop in the original's shape; the window is resizable); Help has the controls and tips; the program is copied to the main folder by the release build.
- **Results:** F-430, F-431; 26 tests; commit `6a8ddce`. The console's start-up screen was tried afterwards and removed on your instruction (it belongs to the firmware).
- **Mistake:** while testing I sent keystrokes to a window that did not have the focus: they went to your browser. Nothing was saved or sent; I stopped and deleted the screenshots. The menu is now tested only through the program's own event handling (`--push`).
- **Proposed next step:** see Step 59.
