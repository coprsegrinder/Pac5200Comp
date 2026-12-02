# Step 63 report: the Sound page, part 2 (output filter)

- **Step completed:** the Sound page has an Output Filter: Off, Soft (the default, your decision) or Warm, kept in the settings file.
- **Approach:** first the sound path was measured (a replay of 6,000 frames of the game's POKEY writes at 44.1 kHz and at 8 times the rate through a good filter): the game uses a 31,960 Hz tone (AUDF 0) on the title screen that folds down to 12,140 Hz in the plain samples, about 33 dB below the music, 12 dB above a clean conversion. The chip model now also makes its sound at four times the rate beside the plain samples; the program low-passes that at 20 kHz and takes every fourth sample (Soft), or adds a 5 kHz low-pass and a 140 Hz high-pass (Warm). Off is the plain samples, exactly as before.
- **Files affected:** `src/port/hw/.../audio.{hpp,cpp}` (the high-rate copy), `machine.{hpp,cpp}` (`enable_hq_audio`, `hq_audio`), `src/port/app/sound.hpp` (`OutputFilter`), `menu.hpp` (the item), `settings.hpp` (`output_filter`), `main.cpp`, new `tests/test_filter.cpp`, the CMake files, the other tests, `docs/sound-page.md`, the logs, the progress table.
- **Verification:** 5 filter tests (the 32 kHz tone: 929 in the plain samples, 0.8 in Soft, 61 dB down; responses on sine waves; counts; Off is the plain sound; the plain samples unchanged by the copy), the menu and settings tests, the real program (largest sample 16,380 off, 17,843 soft, 15,620 warm; the filter read, changed and written), a picture of the page, eight hand mutations (seven detected, one equivalent), the whole `build_port.py` and the reconstruction check.
- **Results:** see the commit (all pass).
- **Outstanding issues:** none. The sound has not been heard by a person: that is your test.
- **Manual test for you (5 minutes):**
  1. Start `pacman5200.exe` and wait on the title screen (before pressing Enter): it plays a siren-like tune. Press Escape, open **Sound**, go Down twice to **Output Filter**.
  2. Press Escape twice to resume and listen to the title tune with **Soft** (the default). Then set the filter to **Off** (Left or Right on the page) and listen again: with Off you may hear a faint thin whistle high above the tune (the folded-down tone); with Soft it should be gone. If you hear no difference, tell me that too: it is a quiet effect (33 dB below the tune).
  3. Set the filter to **Warm** and listen to a game (press Enter to start): the sound should be duller on top and thinner at the bottom, like a small TV speaker.
  4. Choose the one you like best; close and restart: it should be remembered.
  Tell me what you heard with each of the three, and which you want as the default.
- **Next step proposed:** Step 64, the Controls page (the controls of the device in use, with icons drawn by the program). I'll ask you the menu layout decision there.
