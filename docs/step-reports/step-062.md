# Step 62 report: the Sound page, part 1 (volume and mute)

- **Step completed:** the pause menu has a Sound page (after Graphics Options) with Master Volume (0-100 % in tens, audio taper) and Mute, kept in the settings file.
- **Approach:** a small module (`src/port/app/sound.hpp`) multiplies the samples handed to the speaker by a gain that moves over one frame; the game's own sound is never changed and at the defaults the samples pass untouched. Your decisions: the page's place (right after Graphics Options) and the audio taper.
- **Files affected:** new `src/port/app/sound.hpp`, `tests/test_sound.cpp`, `docs/sound-page.md`; changed `menu.hpp` (the page, a `%` glyph, five main items), `settings.hpp` (volume, mute), `main.cpp`, the CMake files, the tests of the menu, the settings and the program, the logs, the progress table.
- **Verification:** 6 sound tests, the menu and settings tests, the real program (the same game at 100 %, 50 % and muted: peak 16,380, 4,095, 0), a picture of the page, seven hand mutations (five detected, two equivalent), the whole `build_port.py` and the reconstruction check.
- **Results:** see the commit (all pass).
- **A fault found on the way:** the first version started from full volume, so a muted or quiet saved setting began with one loud frame; the program test caught it and it is fixed (the saved setting is in force from the first sample).
- **Outstanding issues:** none.
- **Manual test for you (3 minutes):**
  1. Start `pacman5200.exe` and press START (Enter) so the game plays its start tune.
  2. Press Escape, choose **Sound** (third item), and press **Left** a few times: the number goes 90 %, 80 % ... and the bar shortens. Press Escape twice to resume: the sound should be quieter, and the quieter the lower you set it.
  3. Open the page again, go Down to **Mute** and press Enter: resume; there should be no sound at all. Turn Mute off again.
  4. Set the volume back to 100 %: the sound should be as loud as before the page existed.
  5. Close and restart the game: the volume and mute you left should still be set.
  Tell me whether the steps feel even (each a similar change in loudness), whether there was any click when you changed the volume, and whether the settings were remembered.
- **Next step proposed:** Step 63, the Sound page, part 2: the output filter Off / Soft / Warm. First I will examine what the 5200's sound path already does, and I'll ask you the decisions that depend on it.
