# Audio subsystem of the port (Stage 78, second part)

Tools: `tools/capture_hw.py run audio` (Altirra's POKEY writes and status), `tests/test_audio.cpp`, `tools/build_port.py --mutations` (13 new faults). Library `src/port/hw` (class `pm::hw::Audio`). Findings F-376 to F-382, tests T-321 to T-327. Builds on `docs/hardware-subsystems.md`.

## 1. What the game needs and what is built
The core writes POKEY's registers through its register log (F-282); the platform layer has to turn them into sound. The game's sounds (F-378) are pure tones only: every AUDC value is `$A0`-`$AF` or 0, from the 64 kHz divider, with AUDCTL `$84` or 0 in the ghost-eaten sound.

User decision (Step 50): a digital model of the chip, not an event synthesiser. `Audio` repeats POKEY cycle by cycle (machine clock 1.79 MHz, 114 cycles a line, 29,868 a frame):

| Part | Model | Evidence |
|---|---|---|
| prescaler | a 64 kHz tick every 28 cycles at (t + 22) mod 28 = 0, a 15 kHz tick every 114; channels 1 and 3 may count the machine clock | F-376 (64 kHz, Altirra); the others documented |
| dividers | count down from AUDF + 1 (+ 4 at the machine clock), reload from the current AUDF at zero, 16-bit pairs (+ 1, + 7) | F-376, F-379 |
| channel output | at a fire: pure tone toggles, else the noise bit (4-bit, 9-bit or 17-bit counter), the 5-bit counter gating | F-379 |
| high-pass | channel 1 (2) XOR its value latched at the last fire of channel 3 (4) | F-379 |
| mix | the four volumes (forced by AUDC bit 4 or when the output is high) summed, centred, averaged over each of the 44,100 Hz output samples | F-382 |

`render_frame(out, samples, capacity)` takes a pass's register log (each write at the cycle of its scan line) and runs one frame; `run` and `write` are the cycle-level interface the tests use.

## 2. How it was checked
- **Against Altirra** (`tools/capture_hw.py run audio`): every write to POKEY with its cycle, and Altirra's `.pokey` text at 601 vertical blanks of the start jingle and the first frames of play (the debugger prints, for every channel, the cycles until its divider fires). The model replays the writes and must show the same cycles at the same moments: 2,404 of 2,404 equal (F-376). This fixed the prescaler phase (22 of 28) and showed that Altirra's printed `Output` flip-flop cannot be compared (F-377).
- **Structurally** (F-379): clock modes and 16-bit pairs by their documented periods; the 4-bit and 9-bit polynomials by period and balance; the 17-bit counter against the one verified for RANDOM; forced volume; the high-pass filter; the siren of the translated core through the log; the scan-line timing of a write.
- **Not by waveform**: Altirra can record audio only through its File menu, which cannot be driven reliably (F-380).

## 3. Altirra runs are silent
You asked whether tests can run muted. Every Altirra run now starts with `Audio: Mute = 1` in its portable settings (`tools/altirra_run.py`, `ensure_muted`); emulation is unchanged (POKEY still runs, only the output is silent).

## 4. Limits (F-382)
- No sample-level reference: the sound as heard, the linearity of the DAC (Altirra has a non-linear option) and the analogue filtering are not verified.
- The 5-bit and 4-bit counters' taps, the 15 kHz phase and the 5-bit gating follow the documentation; the game does not use them.
- Altirra's frames are 29,865 and 29,871 cycles; the model's 29,868.
