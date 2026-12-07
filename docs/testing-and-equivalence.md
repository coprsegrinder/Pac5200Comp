# Testing, equivalence and the remaining differences (Step 77, Stages 84-90)

Measured on 2026-12-07 on the project's machine (Windows 11, i5-12400F, NVIDIA driver, 180 Hz display). Findings F-502 to F-507, tests T-487 to T-491.

## 0. How to test
| What | Command | Needs |
|---|---|---|
| Everything automatic, four builds | `python -I tools/build_port.py` | `analysis/` for the comparisons |
| One build | `ctest --preset gcc-release` | the same |
| Undefined behaviour | `cmake --preset gcc-ubsan`, build, `ctest --preset gcc-ubsan` | the same |
| The ROM rebuild | `python -I tools/build_reconstruction.py` | cc65 |
| The documents | `python -I tools/check_docs.py` | - |
| Faults planted on purpose | `python -I tools/mutation_run.py`, `python -I tools/build_port.py --mutations` | long |
| By hand | `play-test.md` | your eyes and ears |

Results of every run, failures included: `test-log.md`. Open items: `known-issues.md`.

## 1. The stages
| Stage | Evidence | State |
|---|---|---|
| 84 Unit testing | the game's routines against the original code's results (`tests/test_{lowlevel,ghosts,player,session,game,main,intermission,front,tables}.cpp`); the hardware models (`test_{hw,video,audio,shadow}`); the added features (`modernization.md` section 5, `mutation-run.md`); line coverage, section 2 | done |
| 85 Integration testing | `test_machine` (whole frames), `test_achievements_game` (whole games), the `app_*` tests (the program run headless with menus, pads, settings files), the picture and shader tests | done |
| 86 Functional equivalence | section 3 | done |
| 87 Behavioural equivalence | section 3: RAM state frame by frame, pictures cell by cell, RANDOM values, processor checkpoints, sound by correlation | done |
| 88 Performance and compatibility | section 4 | done for this machine (G3) |
| 89 Regression and edge cases | `tools/build_port.py` (4 presets), the bit-exact reconstruction, random play under a trapping build (section 5), damaged settings and achievement files, pads plugged and unplugged | done |
| 90 Discrepancy analysis and correction | section 6 | done: one fault corrected, the rest listed |

## 2. Line coverage of the tests (`gcc-debug` with `--coverage`, 64 tests, gcov)
| Part | Lines executed |
|---|---|
| The game (`src/port/core`) | all but 9 lines |
| Hardware models (`src/port/hw`) | 83 % to 100 % by file; lowest: `antic.cpp` 89 %, `cpu6502.cpp` 90 % |
| The added features (`src/port/app` headers) | 83 % to 100 % by file; lowest: `gl_api.hpp` 83 %, `gl_chain.hpp` 88 %, `presenter.hpp` 88 % (mostly lines of failure handling) |
| The program (`main.cpp`) | 79 % (options and device handling no test reaches) |
| Total | 7,039 of 7,460 (94.4 %) |

The game's lines never executed: the unused `NotImplemented` return (`core.cpp:10`), a carry and the third scene's copy in the intermission (`intermission.cpp:131, 244`), a return after the extra-life jingle (`main_loop.cpp:208`), a branch the code's comment calls unreachable (`player.cpp:63`), and one of the two game-over paths of `session.cpp:280-282`. The debug build leaves out `achievements_game`. Coverage says a line ran, not that its result was checked.

## 3. Equivalence with the original (Altirra)
| Run | Frames equal | Goes through |
|---|---|---|
| `frames_play` | 2,432 | title, start, dots, 2 deaths; 796,320 picture cells equal |
| `frames_play2` | 2,328 | two players, dots, 2 deaths, 1 change of turn |
| `frames_clear2` | 2,332 | dots, 2 board clears (scripted), the intermission, 3 boards |
| `frames_events` (Step 78) | 14,848 | moves of the stick: 7 power pellets, 7 ghosts eaten, a fruit, the extra life, 4 deaths, game over, pause, RESET and a new game; 412 reads of RANDOM |

The sticks stay centred in the first three. In Step 77 they were the only runs, and none of their frames had a power pellet, a ghost eaten, a fruit, the extra life, game over or a pause (F-503). **Closed in Step 78** by the run `frames_events`: its inputs are in `tests/script_events.txt` (moves found by a search with the port, then given to Altirra), with the score set to 9,990 and the dot count to 79 at frame 1,150 in both, so that the extra life and the fruit come early. Repeat: `python -I tools/capture_frames.py events 0 script`. The test goes through this run in the optimized builds only: it is too slow for the builds without optimization, which report it as skipped.

Pictures: `test_video` draws 79,632 cells of each captured scene as Altirra did, now also blue ghosts (frame 1,880 of this run), a ghost's eyes (1,960), Pac-Man caught (9,600) and the death animation (9,680): 0 cells differ. Repeat: write the debugger lines of `capture_frames.script_commands` to a file, then `CAPTURE_EXTRA=<file> python tools/capture_video.py <name> <frame> start`.

## 4. Performance and compatibility
Release build, 900 frames from the start of a game, muted, windowed:
| Setting | Frames a second (original 59.92) | Machine, average / most |
|---|---|---|
| FPS native, shader off / aperture / zfast / guest | 59.93 / 59.97 / 59.94 / 59.97 | 1.8-1.9 ms / 4.3-16.1 ms |
| FPS unlocked, the same four | 59.93 to 59.97, about 180 pictures a second | 2.0 ms / 3.3-12.8 ms |

A frame has 16.7 ms. Not measured again: the sound latency (45 ms, Step 55; the runs here are muted).

Compatibility: `pacman5200.exe` needed `libgcc_s_seh-1.dll` and `libstdc++-6.dll`, which are in the compiler's folder only, and did not start without that folder on the PATH (F-504). **Corrected:** the `g++` build now has these libraries inside it (`src/port/app/CMakeLists.txt`); it needs `SDL2.dll` and Windows' own libraries. The CRT shaders also need the folder `third-party/crt-shaders/` beside the program.

## 5. Random play
Three random players (stick and keys, RESET among them), 150,000 frames each, native FPS, headless and muted, under the trapping build (`-Wno-error=sign-conversion`): no trap, 170 deaths. The pause menu, the shaders and the unlocked picture are not part of this.

## 6. Remaining differences and open items
| # | Item | Effect | Proposed |
|---|---|---|---|
| G3 | One machine, one graphics driver, one version of Windows | unknown elsewhere | try on another machine before a release |
| D4 | A key press is delivered once (the console repeats; the game ignores a repeat) | none for the game | leave |
| D5 | Sprite positions apply to a whole frame; screen memory changes are not shown mid-frame (F-400) | none seen | leave |
| D8 | The program contains data of `5200.rom` (status-line font, firmware for the timing shadow) | the binary must not be shared | decide before a release |
| S1 | Sound is compared by correlation (0.969 median, Step 56), not sample by sample; the DAC is taken as linear (F-382) | none known | leave |
| T1 | The start of a game takes one frame in the port, three in the original; those frames are not compared | not visible | leave |
| T2 | The halting pattern for HSCROL 0-3 comes from the game's own run, and why it differs from the test cartridges is unexplained (`timing-shadow.md` section 3) | none for this game | leave |

Closed in Step 78: G1 (the comparison gap, section 3), G2 (after RESET the timing shadow now goes on following: the original's RESET jumps to its own start-up at `$8391`, not to the firmware's), G4 (the three warnings in `interpolator.cpp`).

Closed earlier and superseded here: F-398 (Step 53), F-403 (Step 56), the open row T-337.
