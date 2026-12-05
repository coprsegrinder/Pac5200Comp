# Step 68 report: achievements, the list and the detection

- **Step completed:** the 27 achievements you approved are detected from the game's state. They are not yet saved or shown (Steps 69-71).
- **Approach:** `achievements.hpp` reads the state after each frame; the game is never written.
- **Files affected:** `src/port/app/{achievements.hpp (new),main.cpp,CMakeLists.txt}`; `tests/{test_achievements.cpp,test_achievements_game.cpp (new),CMakeLists.txt}`; `docs/{achievements (new),state-and-algorithms,platform-program,findings-log,test-log,glossary,progress}.md`.
- **Verification:** unit tests, real games, a program test, 14 deliberate faults, `build_port.py`, the reconstruction check (T-436 to T-442).
- **Results:** all pass: debug builds 51 of 51, release builds 52 of 52 (the real-game test runs in the release builds only: too slow in debug); reconstruction byte-identical.
- **Found on the way:** the fruit, never seen in the earlier recorded runs, does appear and pay points.
- **Outstanding issues:** the limits in `docs/achievements.md` section 5.
- **Manual test:** none needed yet: nothing new is visible while playing.
- **Approved:** by you, 2026-12-05.
- **Next step proposed:** Step 69, the sealed achievements file.
