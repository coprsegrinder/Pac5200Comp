# Modernization plan (third part): the features of PacAtari8Comp

**Asked for:** 2026-12-01. Bring the modernization features of the user's Atari 8-bit port into this project, adapted to its architecture. **Excluded by the user:** resolution selection and FPS selection (FPS Native/Unlocked already exists here, Step 59). **Workflow:** one step at a time, each reported and verified, never the next step without the user's explicit approval; the user decides each open question when it is needed.

**Reference:** https://github.com/coprsegrinder/PacAtari8Comp, version 1.0.0 (commit `3747ecc`), examined 2026-12-01: its README, `docs/67`-`75` (front end, menu, FPS, CRT shaders, controls and pads, sound page, saved settings, achievements, first run) and the sources `src/c/shell/*` (menu, controls, haptics, achievements, settings, sound, icons, SHA-256), `src/c/render/slang.c`, `png.c`, `src/c/platform/win32/*`. Not run, not every file read.

## 1. The reference's modernization features

| Area | Feature | How the reference does it |
|---|---|---|
| Graphics | Windowed / borderless fullscreen | Win32 window; `display_fit`: whole-number scale when the picture fills at least 85 % of the area, otherwise fitted; never stretched; nearest pixel |
| Graphics | Three CRT shaders (crt-guest-advanced-ntsc, zfast-crt-composite, crt-aperture), chosen live | libretro "slang" presets read by its own parser (`slang.c`) and PNG reader (`png.c`), turned into GLSL 450 and run by its own OpenGL 4.5 pass runner (`win_gl.c`); shader files are third-party (GPL), 318 KB |
| Controls | Keyboard; Xbox pads; DualShock 4 and DualSense over USB and Bluetooth; a second pad is player 2; the pad drives the menu | XInput plus a raw HID driver (`padhid.c`, `win_pad.c`) |
| Controls | Controls page: the controls of the device last touched, with icons drawn by the program | `controls.c`, `icons.c` |
| Controls | Rumble and light bar follow the game (power pellet, ghost eaten, death, extra life, board cleared); Vibration and Light Bar each Off / Light / Heavy, greyed out when no capable pad | `haptics.c`, a state machine fed a snapshot of the game each frame |
| Controls | A button held down from the menu never reaches the game | hold-off until all action inputs are released |
| Audio | Master volume (0-100 % in tens, audio taper), mute | gain stage after the game's own sound |
| Audio | Output filter Off / Soft / Warm | chip at 4x rate low-passed (Soft); Soft plus 5 kHz low-pass and 140 Hz high-pass (Warm) |
| Menus | Pause menu: Resume, Graphics, Controls, Sound, Achievements, Quit; F1 help of the function keys | `menu.c` model, drawn into the picture |
| Settings | Everything set is remembered in `save/settings.ini` in the game folder; a bad file never stops the game | `settings.c` |
| Achievements | 27 achievements found by watching the game state; score and level ones only in games started at level 1; toast drawn into the picture, chime, gold light-bar flash; Achievements page; sealed file (`save/achievements.pma`, HMAC-SHA-256), a hand-edited file is put aside as `.bad` | `achieve.c`, `sha256.c`, `win_toast.c` |
| Not modernization | First-run ROM install, Windows release zip, replay files (test tooling) | not applicable here (private project, the program reads `Pac-Man.a52` directly) |

## 2. This project today (baseline, commit `8b63330`)

Present: borderless fullscreen (default) and a resizable window; pause menu (Resume, Graphics Options, Help, Quit Game); FPS Native/Unlocked (excluded); keyboard and one gamepad (menu navigation included); Help pages for controls and tips. Missing: settings file, volume, mute, filter, Controls page, rumble, light bar, second pad, achievements, toast, CRT shaders. Differences: the picture is 336 x 240 (1.4 : 1, the reference's is 384 x 240, 1.6 : 1); scaling is "largest fit, sharp-bilinear", not the 85 % whole-number rule; the program uses SDL2 (2.32.10) and C++, the reference plain Win32 and C99.

**Baseline:** 27 of 27 tests pass (`ctest`, gcc-release, 110 s); the last full `tools/build_port.py` passed (4 presets, format, RAM layout, module layers); `tools/build_reconstruction.py` byte-identical; `pacman5200.exe` SHA-256 begins `56ae38c6`.

## 3. Transfer, adaptation, exclusion

| Feature | Verdict | Notes |
|---|---|---|
| Settings file | transfers (rewritten in C++) | the folder is the program's own folder, as the reference |
| Volume, mute, filter | adapts | first examine what this project's sound path already does (the chip is modelled cycle by cycle; the reference's 4x oversampling may not be the same problem) |
| Controls page, icons | adapts | the 5200 keypad (START, `*`, `#`, pause, reset, digits) replaces Select/Option/Start; icons drawn by the program in the existing 5x7 font canvas |
| Pads | adapts, simpler | SDL 2.32 supports Xbox, DualShock 4 and DualSense, rumble and the PlayStation light bar (`SDL_GameControllerRumble`, `SDL_GameControllerSetLED`): no raw HID driver is needed |
| Haptics | adapts | the events are read from this project's own game state (`Ram`: ghost modes, death phase, lives, board cleared) after each frame, never written back |
| Achievements | adapts | the 27 are re-derived for the 5200's rules; detection reads `Ram`; SHA-256 and HMAC written here (no library) |
| Toast, chime, flash | adapts | toast drawn into the picture (the reference found separate windows invisible in fullscreen) |
| CRT shaders | transfers with an architectural change | needs an OpenGL 4.5 picture path; this project presents through the SDL renderer. The change is made only after the user's approval (Step 72); fallback to the present picture when OpenGL 4.5 is missing |
| Resolution list, FPS list | excluded by the user | |
| Raw HID, XInput, WGL, GDI, WASAPI | not applicable | SDL2 covers them |
| First-run ROM install, release zip, replay files | not applicable | |

**Dependencies:** none for code. For the CRT shaders: the third-party shader files (GPL; guest.r, Greg Hogan/SoltanGris42 with metallic77, EasyMode) copied unmodified from the reference repository with credits and licence text; the user decides this when Step 72 is proposed. SDL2 is already a dependency.

**Risks:** OpenGL 4.5 drivers other than NVIDIA were not tried by the reference (the guest shaders may need adjustments); the shaders were made for a 384-pixel-wide picture (this project's is 336 wide); the Unlocked mode's 1344 x 960 canvas must be the shader's input; real pads can only be tested by the user (the reference was written without a pad at first and needed three fixes after the owner's tests).

## 4. The steps

Every step ends with a report and a stop. Open decisions are put to the user at the step they belong to.

| Step | Content | Verification | The user's part |
|---|---|---|---|
| 60 | This plan and the comparison in the docs | documents only | approve |
| 61 | Settings file `save/settings.ini` (display mode, FPS), bad-file tolerance | unit tests, program test | decide: where saved files go if the folder is not writable |
| 62 | Sound page, part 1: master volume and mute, the page, saved; bit-exact at the defaults | unit tests, comparison with the present sound | decide the page's place in the menu |
| 63 | Sound page, part 2: output filter Off / Soft / Warm (after examining the present sound path) | measurements | listen |
| 64 | Controls page: device detection (keyboard, Xbox, DualShock 4, DualSense), icons | unit tests, pictures | decide the menu layout (Help merge) |
| 65 | Gamepad completion: the whole 5200 keypad on a pad, second pad as player 2, hot-plug, held button not reaching the game | unit tests, program test | test with a pad |
| 66 | Rumble and the Vibration setting | unit tests | test with a pad |
| 67 | Light bar and the Light Bar setting | unit tests | test with a PlayStation pad |
| 68 | Achievements 1: the list and the detection from the game state | unit tests, real games | decide the list |
| 69 | Achievements 2: the sealed file | unit tests, tampering tests | |
| 70 | Achievements 3: the Achievements page | unit tests, pictures | |
| 71 | Achievements 4: toast, chime, gold flash | unit tests | look and listen |
| 72 | Presentation architecture: an OpenGL pass-through that looks like the present picture | pixel comparison | approve the change; decide the shader files |
| 73 | Slang preset reader and PNG reader | unit tests | |
| 74 | OpenGL pass runner, crt-aperture and zfast-crt-composite | unit tests, pictures | look |
| 75 | crt-guest-advanced-ntsc (19 passes), the CRT setting in the menu and the settings | pictures | look |
| 76 | Final: menu layout, full regression run, full mutation run, documents consolidated | everything | final approval |

A step may be split further when it proves too large.

**State (2026-12-07):** Steps 60 to 76 are approved: the modernization is complete. What the program has now is described in `docs/modernization.md`.

## 5. Principles kept throughout

The game's own state is never written by a modernization feature (they read the machine's state after a frame); the existing tests keep passing; every setting has a default that equals today's behaviour; documents are written with each step; the user's beginner-friendly instructions accompany every manual test.
