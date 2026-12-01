# The frame driver (Stage 78-80, Step 52)

Library `src/port/hw` (`Machine`), test `tests/test_machine.cpp`, tool `tools/capture_frames.py`. Findings F-392 to F-401, tests T-334 to T-341. Builds on `docs/hardware-subsystems.md`, `docs/audio-subsystem.md`, `docs/video-subsystem.md`, `docs/interrupts-and-main-loop.md` and `docs/external-interface.md` section 1.2 (the contract with the firmware).

## 1. What a frame is
`Machine::run_frame(input, key, samples, capacity)` runs, in this order (F-392):
1. the firmware's vertical blank: RTCLOK, the pots into `$11-$18`, the shadows into the chips (display list, DMACTL, nine colours) unless CRITIC is set;
2. the game's deferred handler (`interrupts::vertical_blank`);
3. the main pass: `main_loop::main_pass` with the collisions and RANDOM of `Hardware` (Step 49); when it asks for the intermission, this and the next frames run `intermission_step` until it is done, then `finish_intermission` and `finish_pass`;
4. the pass's register log: the video registers at once, the POKEY writes to `Audio`;
5. the display-list interrupts, one at the last scan line of each display-list instruction with the interrupt bit, through the vector at `$0206`, their writes timed as measured (F-393);
6. the picture (`Video::render`) and the frame's samples.
A key replaces the vertical-blank handler of its frame; START and RESET restart the game (`start_game`, its frame wait taken at once). `power_on` takes the RAM image the firmware leaves at the hand-over and runs the start-up and the start of a game.

## 2. How it was checked (user decision: per-frame replay)
- `capture_frames.py` records, at each vertical blank of Altirra's run (START at frame 700), CRC-32 of eight ranges of RAM (all but the firmware's bytes, the three variables the handlers write and the stack). The test runs the machine with the same key and requires every state of the machine to be one of Altirra's, in order (F-394). The original's passes that outlast a frame are half done at the vertical blank; the machine never shows such a state, so up to 12 of Altirra's frames may lie between two matches (10 occur in 2,430).
- The machine's picture after a matched frame equals Altirra's picture of it (the scenes of Step 51), 796,320 cells (F-395).
- The sound has the rate of the frames and the jingle (F-399).

## 3. Limits
Not modelled: pass duration (so RANDOM cannot be exact over long runs, F-403), the timing of the writes inside a pass, the firmware's attract rotation and key repeat, CRITIC set by the game (F-400).

## 4. The intermission (Step 53)
The main loop starts a pass whenever FrameWait is clear (F-402). A pass re-arms it at its start and the vertical blank clears it, so a pass that ends within its frame waits for the next vertical blank; but the intermission's last wait returns at a vertical blank, and when the routine ends FrameWait is clear: the next pass (the set-up of the new round) follows in the same frame. `Machine::run_frame` does this. The scripted run (two board clears: the first goes straight to the next round, the second shows the movie) is then equal to Altirra for 2,285 frames, to its frame 2,558, where the first RANDOM-dependent value differs (F-403).

## Step 56: the machine follows the original's time
`Machine::power_on()` runs the console's firmware in the timing shadow to the hand-over and starts the core from the RAM it leaves; `run_frame` then runs one window of the shadow per frame (`docs/timing-shadow.md` section 5): RANDOM for the pass is the value the original read, a pass runs only in the frames in which the original started one, and the core's start of a game waits for the original's. `power_on(Ram)` (a RAM given, no shadow) and `use_shadow(false)` keep the earlier behaviour for the tests of the core alone. The comparison with Altirra is frame by frame (`test_machine`).