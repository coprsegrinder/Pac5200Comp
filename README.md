# Pac-Man (Atari 5200): a native Windows port

The Atari 5200 Pac-Man cartridge, disassembled, documented and re-written in C++17 as a native Windows program, with optional modern features added around the game.

**No game or firmware file is included, in the repository or in the program.** You need your own cartridge image, `Pac-Man.a52` (16 KB), and your own console firmware, `5200.rom` (2 KB, the 4-port console's). If either is not beside the program, the program asks for it in an Open window on the first start (Windows) and keeps a copy beside itself; the Open window is not covered by the automatic tests.

**Status:** closed on 2026-12-08. The game is translated and equals the original on the compared runs. Private project, no release published; the program is built from source (`docs/building.md`) and reads both files when it starts. What is open or was not checked: `docs/known-issues.md`.

## Screenshots

The program's own pictures, enlarged three times without smoothing, with no CRT shader.

| Start screen | Pause menu |
|---|---|
| <img src="docs/images/start-screen.png" alt="The start screen" width="400"> | <img src="docs/images/pause-menu.png" alt="The pause menu" width="400"> |

| Gameplay | Blue ghosts |
|---|---|
| <img src="docs/images/gameplay.png" alt="A game in play" width="400"> | <img src="docs/images/gameplay-blue-ghosts.png" alt="Blue ghosts after a power pellet" width="400"> |

## Modernization features

The game's rules, speed and sounds are the original's. The additions only read the game's state; none of them writes to it. Two are on by default and make it look or sound unlike the console: **FPS Unlocked** and the **Soft** sound filter. Both can be switched off.

### Picture
- **Borderless fullscreen** (default) or a resizable **window** (F11). The picture keeps its 336 x 240 shape, centred, as large as fits.
- **Scaling** (Graphics Options; Fill by default): Fill draws the picture as large as fits; Sharp keeps to whole-number sizes, so that every pixel is the same size.
- **Frame Counter** (Graphics Options, under Frame Rate; off by default): a small readout of the pictures shown each second, top left.
- **Statistics** (main menu, under Achievements; G9): nine lifetime totals (games, play time, high score seen in play, wafers, power pills, ghosts eaten, deaths, most lives held, longest game), kept in the same sealed file as the achievements. A file from before the statistics is still read.
- **Resolution** (Graphics Options, under Display Mode): the same 20 window sizes in every port (4:3, 16:9, 16:10, 21:9). Choosing one makes the window that size; in fullscreen the row shows the desktop size.
- **FPS Native or Unlocked.** Unlocked draws a picture for every refresh of the display, so Pac-Man and the ghosts glide between the game's steps. Only sprites are smoothed, at a cost of about two frames of lag in their motion. Intermissions always run at the game's own rate.
- **CRT shaders:** off (default), crt-aperture, zfast-crt-composite or crt-guest-advanced-ntsc. They need OpenGL 4.5; without it the program draws as before.

### Sound
- **Master volume** (0 to 100 % in steps of 10) and **mute**.
- **Output filter:** Off (the plain samples), **Soft** (default; removes the audible fold-down of a very high tone) or Warm (a small television speaker).

### Controls
- Keyboard, Xbox pads, DualShock 4 and DualSense; other pads are shown with the Xbox layout. Pads can be plugged in and out at any time.
- **Two pads:** one for each player. Whoever starts the game is player 1, and a menu line swaps the pads.
- **Controls page** showing the keys or buttons of the device you used last, with icons drawn by the program.
- **Vibration** (Off, Light, Heavy) for a power pellet, a ghost eaten, Pac-Man caught, an extra life and a board cleared.
- **PlayStation light bar** (Off, On): yellow in play, blue while ghosts are blue, white for a ghost eaten, red when caught.
- A button still held when the menu closes does nothing until it is let go. Unplugging a pad during a game opens the menu.

### Around the game
- **Mouse in the menu:** move over an item to mark it, left button = Enter (on a value the half of the row is Left or Right), right button = Esc, wheel = Up/Down.
- **Pause menu** (Escape, or the pad's View, Share or Create button): Resume, New Game, Graphics Options, Sound, Controls, Achievements, Help, Restore Defaults, Quit Game. New Game (the console's Reset: back to the title screen; achievements and settings stay) and the last two ask first (the safe answer, No, is marked).
- **27 achievements**, two of them hidden: first dot, ghost combos, boards cleared, score and level tiers, a 15-minute game, lifetime totals. Each is announced with a notice, a chime, a pad pulse and a gold light bar. Score and level achievements count only in games started at level 1.
- **Saved settings** and achievements, in `save/` in the program's own folder. Nothing is written elsewhere. The achievements file is sealed: one edited by hand is put aside.

## Compared with the Atari 8-bit port

[PacAtari8Comp](https://github.com/coprsegrinder/PacAtari8Comp) is the sister port of the Atari 400/800/XL/XE cartridge, and the model for the features above. These are two different cartridges, each translated on its own.

### The games themselves

The two cartridges share the maze size, 260 dots and pellets to clear a board, the scoring, bonus items at 80 and 160 dots worth 100 to 5,000 points, one extra life at 10,000 and two players taking turns. They play differently. "Board" counts from a game started at level 0.

| | Atari 5200 (this one) | Atari 8-bit |
|---|---|---|
| Ghost plan | scatter and chase on a fixed timetable, turning round when a chase starts | 16 fixed patrol routes picked at random, visits to corners, and a chase when a ghost sights Pac-Man |
| Ghost personalities | in a chase: one heads for Pac-Man, one ahead of him, one for a point mirrored through him, one switches to a random spot when close | every chasing ghost heads for Pac-Man |
| Late in a board | ghosts speed up twice as the dots go | from 224 dots the ghosts chase without a break |
| Speed by board | changes at boards 2, 5 and 22; ghosts can outrun Pac-Man late in a board | rises up to board 6; ghosts are never faster than Pac-Man |
| Pac-Man after a power pellet | speeds up | keeps the same speed |
| Blue ghosts, board 1 | about 9.6 seconds, flashing included | about 7.9 seconds |
| Blue ghosts, later boards | shorter on most boards; on board 17 and from board 19 on they stay blue until eaten or the round ends | irregular beyond board 15: from none at all to over 100 seconds |
| Turning | only while the stick is held; on a diagonal the stronger direction wins | the last direction is remembered for the next opening; diagonals are ignored; turning early gains a step |
| Intermissions | short animated scenes, the first after board 2 | none |
| Extra-life sound | yes | none |

### The hardware and controls

| | Atari 5200 (this one) | Atari 8-bit |
|---|---|---|
| Cartridge | 16 KB, with the console's 2 KB firmware | 8 KB, with the computer's operating system |
| Stick | analogue | digital joystick |
| Choosing players and level | keypad `*` and `#` | SELECT and OPTION |
| Starting a game | START | START or the trigger |
| Pausing | PAUSE | space bar |

### The ports

| | This port | Atari 8-bit port |
|---|---|---|
| Language | C++17 | C99 |
| Windows layer | SDL2, OpenGL | Win32, WASAPI, XInput and raw HID, OpenGL |
| What you supply | `Pac-Man.a52` and `5200.rom`, read at each start; asked for in an Open window when missing | the ROM once, chosen on first start |
| Release | none yet; build from source | ready-made zip |
| Random numbers | equal to the original's: a small 6502 core runs the cartridge beside the game, for timing only | the port's own model, so a game plays out differently from the console |
| Picture | 336 x 240; fills the screen or window | 384 x 240; 20 resolutions to choose from |
| Frame rates | Native or Unlocked (the display's rate) | Native, 75 to 180, or uncapped |
| Smoothing | sprites only | sprites, and a mixture of the two frames where they differ |
| Pad buttons | START on Menu/Options, PAUSE on X/Square, RESET held on Y/Triangle, `*` and `#` on the shoulder buttons | fire on A/B, START on Menu/Options, players on View, level on X/Y |
| Opening the menu with a pad | View, Share or Create | Menu and View together |
| High score | the best score from Statistics is put back at the start | saved to a file |
| Achievements | 27; "Second Helping" takes the place of "Pellet Popper" | 27 |
| Platforms | Windows only | Windows; the core also builds and tests on Linux |
| Repository and licence | private; no licence chosen | public; MIT |

## Compared with the arcade game

[PacArcadeComp](https://github.com/coprsegrinder/PacArcadeComp) is the sister player for the 1980 arcade original. The 5200 cartridge is Atari's own rewrite of that game for a different machine.

### The games themselves

**Shared:** four ghosts, 10 and 50 points for dots and pellets, 200 to 1,600 for ghosts, bonus items worth 100 to 5,000, the same scatter and chase timetable, the same seconds of blue time on boards 1 to 16, and animated intermissions.

| | Atari 5200 (this one) | Arcade |
|---|---|---|
| Screen and maze | wide screen, its own maze | upright screen, 224 x 288 |
| To clear a board | 260 dots and pellets | 244 |
| Bonus items appear at | 80 and 160 dots | 70 and 170 dots |
| First ghost in a chase | heads for Pac-Man | the same |
| Second | aims 24 pixels ahead of Pac-Man | aims four tiles (32 pixels) ahead |
| Third | mirrors its own position through Pac-Man | mirrors the first ghost's position through a point ahead of Pac-Man |
| Fourth | chases when far, heads for a random spot when near | chases when more than 8 tiles away, retreats to its corner when near |
| Blue ghosts | run away from Pac-Man | turn at random |
| Blue time on board 17 and from 19 on | they stay blue until eaten or the round ends | none |
| Ghost speed-up | all ghosts, twice, as the dots go | the first ghost only, twice |
| Leaving the ghost house | on timers | by counting dots eaten, with a timer if none are eaten |
| Extra life | at 10,000 points | at 10,000, 15,000, 20,000 or never (operator's switch) |
| Starting choices | 1 or 2 players, starting level | coins; lives and difficulty are operator's switches |
| Stick | analogue | four-way |
| Frames a second | 59.92 | 60.61 |
| Sound chip | POKEY, four voices | three-voice wave generator |

### The ports

| | This port | PacArcadeComp |
|---|---|---|
| Save states and rewind | none | eight slots, and rewind |
| Changing controls | fixed layout | every key can be remapped; the mouse works in menus |
| Pads | two, one for each player | one |
| Picture effects | three CRT shaders from the libretro collection | scanlines, shadow mask, glow, curve, four presets, cabinet surrounds |
| Frame rate | Native or Unlocked | 30 to 144, or unlocked |
| Sound options | volume, mute, output filter | none |
| Game settings | the cartridge's own | the arcade's switches, a text file for rule mods, invincibility |
| Achievements | 27 of its own | the RetroAchievements list for the game |
| High score | the best of earlier runs is put back | saved |
| Files are kept in | the program's folder | `%APPDATA%` |
| Original processor | a 6502 core runs beside the game, for timing only | no processor emulation |
| You supply | `Pac-Man.a52` and `5200.rom` | `pacman.zip` |
| Platforms and release | Windows; build from source | Windows download; also builds on Linux |
| Repository and licence | private; no licence chosen | public; MIT |

## Playing

Build as `docs/building.md` says, then start `pacman5200.exe` in the main folder. It takes `Pac-Man.a52` from the current folder and `5200.rom` from the folder of the cartridge image; `--windowed` starts in a window.

`5200.rom` is the firmware of the 4-port Atari 5200: use a dump from your own console or a copy you have obtained lawfully. Only this file is accepted (check yours with `certutil -hashfile 5200.rom SHA256`):

| Size | MD5 | SHA-256 |
|---|---|---|
| 2,048 bytes | `281f20ea4320404ec820fb7ec0693b38` | `06b250f18983d058c0f156ce7ee88ae48b6eaf11e6f10f21dccf6ac7ffb6a6af` |

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Move | arrows, WASD (both players; Controls > Change bindings changes any key) | D-pad, left stick |
| START | Enter | Menu / Options |
| PAUSE | P | X / Square |
| RESET | Backspace | Y / Triangle, held 1 second |
| `*`: 1 or 2 players | F2 | LB / L1 |
| `#`: starting level | F3 | RB / R1 |
| Keypad digits | 0 to 9 | none |
| Pause menu | Escape | View / Share or Create |
| Fullscreen or window | F11 | none |

## The repository

| Path | Purpose |
|---|---|
| `src/port/` | the game, the hardware models and the program (`docs/source-guide.md`) |
| `tests/` | automated tests |
| `tools/` | scripts that analyse, rebuild and package |
| `docs/` | findings, decisions, step reports; **start at `docs/README.md`** |
| `third-party/` | the CRT shaders (GPL-2.0) |

The disassembly and everything else derived from the cartridge stays on the owner's machine (`docs/decisions/ADR-0001-copyright-policy.md`).

"Pac-Man" and "Atari" are trademarks of their owners; this project is not affiliated with or endorsed by them.
