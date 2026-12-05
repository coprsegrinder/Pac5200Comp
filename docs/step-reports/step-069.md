# Step 69 report: the sealed achievements file

- **Step completed:** what is earned, its date and the lifetime counts are kept in `save/achievements.pma`, sealed; an edited file is put aside as `achievements.bad`.
- **Approach:** as the reference's; format and schedule in `achievement_file.hpp`, using the project's own SHA-256.
- **Added beyond the reference:** an on-screen notice when a file is put aside, cannot be read or cannot be written.
- **Files affected:** `src/port/app/{achievement_file.hpp (new),main.cpp,CMakeLists.txt}`; `tests/{test_achievement_file.cpp,app_achievements_check.cmake (new),CMakeLists.txt}`; `docs/{achievements,saved-settings,platform-program,findings-log,test-log,glossary,progress}.md`.
- **Verification:** T-443 to T-448.
- **Results:** all pass: debug builds 53 of 53, release builds 54 of 54; reconstruction byte-identical; 13 of 13 deliberate faults detected.
- **Outstanding issues:** the limits in `docs/achievements.md` section 6.
- **Manual test:** `docs/achievements.md` has the file; play a little, quit, see `savechievements.pma`.
- **Approved:** by you, 2026-12-05.
- **Next step proposed:** Step 70, the Achievements page.
