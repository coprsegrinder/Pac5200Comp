# The Sound page: volume, mute (Step 62) and the output filter (Step 63)

**Asked for:** Modernization plan, Step 62 (after the reference's `docs/72`). Your decisions: the page sits right after Graphics Options; the volume is 0-100 % in tens on an audio taper. The output filter (Off / Soft / Warm) is Step 63, below.

## The page
Pause menu: Resume, Graphics Options, **Sound**, Controls (Step 64), Achievements (Step 70), Help, Exit Game.

| Item | Choices | Keys |
|---|---|---|
| Master Volume | 0 % to 100 % in steps of 10 (default 100 %), shown with a bar | Left / Right; stops at both ends; Enter does nothing |
| Mute | Off (default) / On | Left / Right / Enter |
| Output Filter | Off / Soft (default) / Warm, round and round | Left / Right / Enter |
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

## The output filter (Step 63)
**What the sound path was like** (measured, F-456): the chip model already averages every output sample over its 40.6 machine cycles, but the game uses a tone that is too high for 44.1 kHz: AUDF 0, 31,960 Hz, on the title screen (and a few times later). In the plain samples it is heard at 12,140 Hz, about 33 dB below the music.

| Filter | What it does |
|---|---|
| Off | The plain samples, exactly as before the page existed (the tone is heard at 12.14 kHz) |
| Soft (default; your decision) | The same chip at four times the rate (176.4 kHz), through a 20 kHz low-pass (127-tap Blackman-windowed sinc), every fourth sample: nothing folds down (the tone: 61 dB lower) |
| Warm | Soft, then a 5 kHz low-pass and a 140 Hz high-pass (2nd-order Butterworth): the cut top and thin bottom of a small television speaker (choices, not measurements) |

`Audio::enable_hq` makes the four-times copy beside the plain samples (which it never changes); `Machine::hq_audio()` gives the frame's copy; `OutputFilter` in `sound.hpp` filters it. The filters run on the sound all the time, so choosing one starts from settled filters. The volume and the mute come after the filter.

Checks: `test_filter` (5 tests: the plain samples unchanged; responses on sine waves; the 32 kHz tone 929 against 0.8; the counts; Off is the plain sound), the menu and settings tests, the real program (the largest sample 16,380 / 17,843 / 15,620 for off / soft / warm), eight hand mutations (seven detected, one equivalent).

Limits: **not heard by a person**; the Warm numbers are choices; a square wave through the sharp low-pass overshoots by 9 % (17,843 of 32,767: no clipping); the sound is one frame of 44.1 kHz samples later by the filter's delay (0.36 ms).

The achievement chime is added before the volume and the mute, so both apply to it (Step 71).
