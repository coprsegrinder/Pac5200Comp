# Play-test checklist, measurements and the remaining differences (Step 55)

Findings F-412 to F-415, tests T-354 to T-357. The program: `build/gcc-release/src/port/app/pacman5200 Pac-Man.a52` (see `docs/platform-program.md`).

## 1. Checklist for you
Tick what you see against what you remember of the original or of Altirra running the same cartridge.

| # | What | Expect |
|---|---|---|
| 1 | Start: the title screen | the PAC-MAN logo, "1 PLAYER GAME", the two instruction texts, a small ghost; the score line at the top in the console's font (if the build found your `5200.rom`) |
| 2 | `*` and `#` on the title screen | `*` toggles one/two players, `#` steps the game level (the text changes) |
| 3 | Enter (START) | the maze, "PLAYER ONE", the start jingle, then play |
| 4 | Arrow keys / WASD | Pac-Man turns at the next junction and moves; the maze tunnel wraps |
| 5 | Dots and the score | dots disappear, the score rises by 10 (the pellets by 50), the high score follows |
| 6 | A power pellet | the ghosts turn blue and slow down, then flash before they recover; eating one gives 200, 400, 800, 1600 |
| 7 | A ghost touches Pac-Man | the death animation and sound, one life less, the round restarts; with no lives left the game ends and the title screen returns |
| 8 | The bonus fruit | appears twice a board, worth its points when eaten |
| 9 | Clearing the board (260 dots) | the maze flashes, the next board; after the second board the intermission movie with its music |
| 10 | P (PAUSE), Backspace (RESET) | the game freezes and resumes; RESET returns to the title screen |
| 11 | Two players (`*` then START) | the players alternate after a death; the first stick (or I J K L) moves the player whose turn it is |
| 12 | Window | starts borderless fullscreen; Escape opens the menu (the game stops, the sound stops); Graphics Options switches to a window you can drag to any size, the picture keeps its shape; F11 switches too; closing the window or Exit Game ends the program |
| 13 | Sound | the siren rises with fewer dots, the pellet sound, the waka-waka; no crackle or gaps |

## 2. Measurements (F-412, F-413)
| Quantity | Result |
|---|---|
| Frame rate with the sound device (the sound clocks the frames) | 59.99 a second over 30 s (the original: 59.92) |
| Cost of a frame (release build) | 1.75 ms on average, 4.9 ms at most, of 16.7 ms |
| Sound queue / underruns / catch-ups | 0 to 33 ms / 0 / 0 |
| Sound latency (queue + 512-sample device buffer) | about 45 ms |
| Frame rate with a timer (no sound device) | 59.73 a second |
| Undefined behaviour | none found: 18 tests and 450,000 frames of three random players (41.7 minutes of game time each) under a trapping build |

## 3. What still differs from the original
| # | Difference | Effect on play | What could be done | Your decision |
|---|---|---|---|---|
| D1 | ~~RANDOM is a model~~ **Done in Step 56 (your decision: exact):** the timing shadow runs the original program beside the core and gives the pass the value the original read at the cycle it read it (18 of 18 values, `docs/timing-shadow.md`) | none | none | done |
| D2 | ~~The firmware's colour rotation is not modelled~~ **Done in Step 56:** the screen saver rotates the colours once ATRACT reaches `$80` (F-416); it shows only in a paused game, as the game resets ATRACT in every pass | none | none | done |
| D3 | ~~The waveform is not compared~~ **Done in Step 56:** recorded from Altirra by `altirra_record.py` and compared in 12 windows: median correlation 0.969, loudness 0.99 of the recording's (F-417) | none known | none | done |
| D4 | Key repeat and bounce: a key press is delivered once; the original's keyboard repeats and the game ignores a key within 10 frames of the last | none for the game | none | no decision |
| D5 | The sprites' hardware positions are written at the top of the frame in the original (lines 1-26) and applied for the whole frame here | none seen in ten pictures (F-400) | none | no decision |
| D6 | No scanlines, no NTSC colour artifacts: the picture is a crisp square-pixel image in Altirra's palette | looks sharper than a television | optional scanline/CRT filter | **Modernization section** (your decision, Step 56) |
| D7 | No fullscreen switch, no settings file, no recording, no second real controller mapping beyond the keys | convenience | add as wanted | **Modernization section** (your decision, Step 56) |
| D8 | The program needs your `5200.rom` at build time for the status-line font and, since Step 56, for the firmware the timing shadow runs (all 2,048 bytes, ADR-0011); a binary built with it must not be shared. Without the file the port builds and plays with the earlier model of RANDOM | none for you | none | no decision |
| D9 | ~~The two-player mode was not compared~~ **Done in Step 57:** equal to Altirra for 2,328 frames, the change of player included (F-428) | none | none | done |

## 4. How to repeat the measurements
`pacman5200 Pac-Man.a52 --frames 1800 --stats` (title screen, silent); `cmake --preset gcc-ubsan && cmake --build --preset gcc-ubsan && ctest --preset gcc-ubsan`; `pacman5200 Pac-Man.a52 --headless --mute --fuzz 1 --frames 150000 --stats` with the ubsan build.
