# Known issues and limits (Stage 98)

Everything known to be open, in one place, as the project was closed (Step 85, 2026-12-08). IDs are never reused (`conventions.md`). Differences from the original keep the letters of `testing-and-equivalence.md` section 6.

## 1. Release and preservation
| ID | Issue | What to do |
|---|---|---|
| K-001 (D8) | The program contained the bytes of `5200.rom` | **Closed** at Step 82: it reads the file when it starts (ADR-0013) |
| K-002 (G3) | Tried on one machine, one graphics driver, one version of Windows | accepted as a limit (Step 85) |
| K-003 | The shaders are GPL-2.0 and are distributed with their sources and licence; the repository is public (kept so, 2026-12-09), but no licence has been chosen for the project, and what a release of the whole of it may contain has not been decided | the release stays local (Step 85); decide the licence before publishing a release (ADR-0001) |
| K-004 | The recordings from Altirra in `analysis/` (the larger part of about 2.3 GB) have not been remade from nothing; what comes from the ROM alone can be (`building.md` section 6) | they and the archive (`building.md` section 8) are on one drive only; a second copy was not made |
| K-010 | `Screenshots/Part of screen cut off.png` (committed at Step 59) was a picture of the game, against ADR-0001 | **Closed:** deleted at the approval of Step 79 (your decision); taken out of the history too at Step 81 (ADR-0013) |

## 2. Differences from the original (none known to be visible in play)
| ID | Difference |
|---|---|
| D4 | A held key is delivered once; the console repeats it and the game ignores the repeat |
| D5 | Sprite positions apply to a whole frame; screen changes in the middle of a frame are not shown |
| S1 | Sound is compared with Altirra by correlation, not sample by sample |
| T1 | The start of a game takes one frame, the original three |
| T2 | One halting pattern of the timing model is taken from the game's own run and is not explained |

## 3. Limits of what was checked
| ID | Limit |
|---|---|
| K-005 | Frame-by-frame comparison covers four runs; higher levels rest on the routine-by-routine tests |
| K-006 | Rumble, light bar and second pad were tried only on the pads at hand (accepted as a limit, Step 85) |
| K-007 | The guest shader's picture has no independent calculation (19 passes) |
| K-008 | Not understood in the original: the use of the font in the ROM at `$7C00`, some RAM bytes (`var_XXXX` in `pm/ram.hpp`), some table bytes |
| K-009 | The hidden credit of outside sources was never tried (F-058) |
| K-011 | Once, a run of the program in `app_settings` ended normally and the test received no output (F-522); not reproduced in 10,000 repeats (Step 84), cause unknown. The test now takes the output through a file and says whether the program reached its end |

## 4. Left in the source on purpose
`pm::step_frame` (`pm/core.hpp`) is the skeleton of Step 38 and is not used by the program.
