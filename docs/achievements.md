# Achievements (Steps 68-71)

**Asked for:** Modernization plan, Steps 68-71 (after the reference's `docs/74`). Step 68 is the list and the detection, Step 69 the sealed file, Step 70 the page in the menu. Step 71 the announcement of an unlock.

## 1. The list (approved by you as proposed, 2026-12-05)
| # | Name | Earned by |
|---|---|---|
| 1 | First Bite | eat a dot |
| 2 | Power Up | eat a power pellet |
| 3 | Ghost Buster | eat a ghost |
| 4-6 | Double Trouble, Triple Threat, Ghost Sweep | eat 2, 3, all 4 ghosts with one power pellet |
| 7 | Clean Sweep | clear a board without dying on it |
| 8 | Close Call | eat a ghost while another dangerous one is within 8 across and 16 down (about two squares) |
| 9 | Fruit Salad | eat the fruit on 3 different boards in one game |
| 10 | Bonus Life | earn the extra life at 10,000 points * |
| 11-13 | High Roller, Six Figures, Arcade Legend | score 50,000 / 100,000 / 250,000 * |
| 14 | New Record | beat a high score of 1,000 or more * |
| 15-18 | Warming Up, Five Alive, Veteran, Unstoppable | reach level 3 / 5 / 8 / 12 * |
| 19 | Marathon | play one game for 15 minutes (53,928 frames, pauses not counted) |
| 20 | Survivor | clear 3 boards in a row without dying |
| 21-22 | Dot Collector, Dot Hoarder | 1,000 / 10,000 dots in total (power pellets are not dots) |
| 23 | Ghost Hunter | 100 ghosts in total |
| 24 | Regular | finish 10 games |
| 25 | Two's Company | finish a two-player game |
| 26 | Second Helping (hidden) | eat both fruits of one board |
| 27 | Quick Draw (hidden) | eat a ghost within 2 seconds of a power pellet |

## 2. Rules
- `*` Score and level achievements do not count in a game started above level 1 (`#` on the title menu).
- The game does not keep its high score; the program puts the saved best score back after each start (the one feature that writes to the game's memory: the six cells of the high score), so New Record is measured against the best of all runs. A headless run does this only with `--achievements`.
- Nothing is watched in a run started with `--intermission` (it forces a board clear).
- A game is finished when the game-over message appears. A game left by START or RESET is not counted.
- Second Helping replaces the reference's "Pellet Popper" (all 4 pellets of a board): here a board is cleared only with all 256 dots and all 4 pellets, so clearing any board would have earned it.
- In a two-player game the boards (deaths, fruits, boards in a row) are kept for each player; the counts and the achievements are the program's, whoever plays.

## 3. How it is built
`src/port/app/achievements.hpp` (no SDL). `snapshot_of` reads what is watched from the RAM; `Achievements::step` compares it with the frame before. `main.cpp` calls it after each frame except those of an intermission. The game is only read. With `--stats` each achievement earned is printed.

| Watched | In the game's state |
|---|---|
| a game being played | `title_state` 0, `var_0029` set (after the start tune), `var_0028` clear, and the machine settled |
| game over | `title_state` 3 |
| turn being handed over | `var_002b` |
| dots and pellets | `dots_eaten` (counts both), `pellet_mask` |
| ghost eaten, combo | mode bit `$40` appears; `eaten_count` + 1 |
| death, board cleared | `death_phase`, `board_cleared` |
| fruit eaten, which one | `var_007f` (its score is shown), `$48` + player (1 or 2) |
| score, high score | the digits of the score line |

## 4. The file (Step 69)
`save/achievements.pma` in the program's folder, beside the settings. 164 bytes: `PMAC`, version 1, 0, 27, 0; then 32-bit little-endian numbers (the bits of what is earned, dots, ghosts, games finished, the time of each of the 27); then a 32-byte HMAC-SHA-256 seal over all of that (`achievement_file.hpp`).

- **Read** once at the start.
- **Written** at once when something is earned or a game is finished; counts of dots and ghosts alone every 10 seconds of play at most; and when the pause menu opens and when the program ends. Through a temporary file and a rename.
- **Edited by hand or damaged** (any bit changed, shorter, longer, not sealed): the file is renamed to `achievements.bad`, unchanged (an older `.bad` is replaced), the achievements start again, and a notice says so for 8 seconds.
- **Cannot be read** (or cannot be renamed): it is left alone, nothing is saved in that run, and a notice says so.
- **Cannot be written:** the game goes on, a notice says so, and the write is tried again every 10 seconds of play.
- **No file in:** headless runs (unless `--achievements FILE`), `--no-settings`, `--intermission`.
- **The seal's limit:** its key is in the source, so somebody who reads the source can seal a file of their own. It keeps out editing by hand only.
- A crash can lose up to 10 seconds of dot and ghost counts, never an achievement already written. Two copies of the program running at once would overwrite each other's file.

## 5. The page (Step 70)
Pause menu, **Achievements**, between Controls and Help.

- 27 entries, 8 to a page, 4 pages. Up/Down (W/S, d-pad, stick) choose one, round the whole list; Left/Right turn the page; Enter or Escape (A, B/Back) go back.
- At the top how many of the 27 are earned. Earned entries are bright with **EARNED**, the others dim; those of a lifetime count show how far (**640 OF 1000**).
- Under the list, for the chosen one: what it asks for; the day it was earned (this computer's time zone) or how far; **ONLY IN A GAME STARTED AT LEVEL 1** where that applies.
- A hidden achievement shows **???** and **HIDDEN ACHIEVEMENT** until it is earned.
- **ACHIEVEMENTS ARE NOT BEING SAVED** when the file cannot be read or written.
- The page only shows: there is no reset.
- Not as your 8-bit port: eight rows and a part below for the chosen one, because of this menu's picture size.

## 6. The announcement (Step 71)
When something is earned, as in your 8-bit port:

- **Notice** (`toast.hpp`): a dark box with a gold rim and a cup, **ACHIEVEMENT UNLOCKED**, the name and the description, drawn into the game's picture at its **top left** for 4.5 seconds, faded in and out; several wait their turn. It **covers the 1UP score and the top left of the maze** while it shows. Its time is the game's frames: the menu hides it and it goes on afterwards.
- **Chime** (`sound.hpp`): C6, E6, G6, C7, 0.44 s, added to the game's sound before the volume and the mute, so both apply. One chime for achievements earned in the same frame.
- **Pads** (`haptics.hpp`): one short pulse (the Vibration setting applies, and with two pads only the player in turn); on a DualShock 4 or DualSense 1.5 s of gold and a lighter gold (the Light Bar setting applies; a death's red goes first).
- There is no setting to switch the announcement off.
- The notice is not in the reference's font (its is the game's 8-pixel one) but in this menu's.

## 7. Checks
- `test_achievements`: every rule from made-up states, and the snapshot from a made-up RAM.
- `test_achievements_game` (needs the cartridge image): the real game played by a simple player in the test. One-player: 256 dots counted on each cleared board, ghosts equal to the game's own count with its score, every fruit caught paid points, one game finished. Two-player: finished once. A game from level 3 with a restart in the middle. The test writes the lives to keep the one-player game going. It plays whole games, so only the two release builds run it.
- `ctest app_achievements`: the program itself earns First Bite.
- 14 deliberate faults, all detected.
- Step 69: `test_achievement_file` (HMAC against RFC 4231 cases 1, 2 and 6; every bit of a file changed in turn; the file on disk and the schedule of writes), `ctest app_achievement_file` (the program writes, reads, puts aside, reports), the seal compared with Python's HMAC both ways, 13 deliberate faults detected.

- Step 70: `test_menu` (the cursor and the pages, what changes the picture, hidden names), `ctest app_menu_achievements` and `app_achievement_file` (the page is given what the file holds), the pages looked at as pictures, 12 deliberate faults detected.

- Step 71: `test_toast`, `test_sound`, `test_haptics` (time, fading, queue, drawing and clipping; the chime's notes, length and limits; the pulse and the gold), `ctest app_achievement_file` (the real program with SDL's silent "dummy" sound device and a virtual DualSense: notice, chime, gold, pulse), both picture routes looked at, 21 deliberate faults detected. Tested and approved by you.

## 8. Limits
- Earned in the real-game runs: First Bite, Power Up, Ghost Buster, the three ghost combos, Fruit Salad, Bonus Life, Warming Up, Quick Draw, Two's Company; in a longer trial run also Five Alive, Marathon, Dot Collector and Second Helping. The others are checked on made-up states only; Close Call in particular was never met by the test player, which keeps away from ghosts, and its distance is a choice not tried by you.
- The write when the pause menu opens is not checked by a test (the same write is, at the end of a program).
