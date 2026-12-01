# The Sound page, part 1: volume and mute (Step 62)

**Asked for:** Modernization plan, Step 62 (after the reference's `docs/72`). Your decisions: the page sits right after Graphics Options; the volume is 0-100 % in tens on an audio taper. The output filter (Off / Soft / Warm) is Step 63.

## The page
Pause menu: Resume, Graphics Options, **Sound**, Help, Exit Game.

| Item | Choices | Keys |
|---|---|---|
| Master Volume | 0 % to 100 % in steps of 10 (default 100 %), shown with a bar | Left / Right; stops at both ends; Enter does nothing |
| Mute | Off (default) / On | Left / Right / Enter |
| Back | | Enter, or Escape |

The volume is the program's own gain, never the Windows mixer's. It is on an audio taper: the gain is the square of the fraction, so 50 % is a quarter of the amplitude (about 12 dB down) and each step is about as loud a step as the next.

## How it works (`src/port/app/sound.hpp`)
- The settings act only on the samples handed to the speaker, **after** the game's own sound is made: the machine's sound is never changed.
- At 100 % and not muted the samples pass untouched, bit for bit (the stage returns without touching them).
- A change moves the gain from the old to the new value over one frame of sound (no click).
- A saved setting is in force from the first sample (`snap`): a muted game does not begin with a frame of sound. (The first version of the program ramped from full volume at the start; the program test showed it: with 50 % saved the peak was still the full peak.)
- The settings are kept in `save/settings.ini` as `volume=0..100` (percent, rounded to a tenth when read) and `mute=on|off`.

## Checks
`test_sound` (6 tests), `test_menu`, `test_settings`, and `ctest app_settings`: the same game of 500 frames at 100 %, 50 % and muted gives the largest speaker sample 16,380, 4,095 (exactly a quarter) and 0. Seven hand mutations of `sound.hpp`: five detected, two change no sample.

## Limits
- **Not heard by a person**: the measurements are of the samples; whether the steps feel even is for you to judge.
- Windows' own volume mixer and mute still apply on top.
- Nothing else of the page yet: the output filter comes in Step 63.
