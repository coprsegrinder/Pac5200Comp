# Step 70 report: the Achievements page

- **Step completed:** the pause menu has an Achievements item listing all 27 with the date earned or the progress; hidden ones show as `???`.
- **Approach:** the page is part of `menu.hpp`, drawn with the menu's own font; the program hands it the progress when the menu opens.
- **Files affected:** `src/port/app/{menu.hpp,main.cpp,CMakeLists.txt}`; `tests/{test_menu.cpp,app_achievements_check.cmake}`; `docs/{achievements,platform-program,controls-page,sound-page,findings-log,test-log,progress}.md`.
- **Verification:** T-449 to T-453.
- **Results:** all pass: debug builds 54 of 54, release builds 55 of 55; reconstruction byte-identical; 12 of 12 deliberate faults detected.
- **Outstanding issues:** the limits in `docs/achievements.md` section 7.
- **Manual test:** start `pacman5200.exe`, Escape, Achievements; Up/Down, Left/Right, Escape.
- **Approved:** by you, 2026-12-05, after your test.
- **Next step proposed:** Step 71, the notice of an unlock (toast, chime, gold flash).
