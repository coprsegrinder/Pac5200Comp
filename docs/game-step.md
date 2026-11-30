# The game step of the port (Stage 77, sixth part)

Tools: `tools/oracle_vectors.py` (one generator with eight scenarios, 1,000 vectors), `tests/test_main.cpp`, `tools/sim6502.py` (`hw_map`), `tools/build_port.py --mutations` (16 new faults). Findings F-350 to F-354, tests T-289 to T-294, decision ADR-0009. Builds on `docs/round-board-and-death.md`.

## 1. What was translated
`pm::main_loop::game_step` (`$87D3`, 814 bytes, module `main_loop`): one pass of the game while the title state is 0. In order:
1. the blinking player label; `var_0024` = 2 draws the level marks and starts the title run;
2. `var_0028` (the start screen) shows the player labels; a cleared board runs the board-clear sequence (`$8C3B`, five phases: silence, hide the sprites, flash the walls, the intermission, the next board);
3. the start jingle (64 frequency pairs every fourth pass, the sprites appear at the 41st);
4. the player switch after a death (`resume_game`) and its waits;
5. in play: the pellets blink; a death in progress runs `death_animation_step`/`draw_death`; an eaten ghost's pause runs `ghost_eaten_sound`; otherwise ghost states and bonus, then the **collisions**, the bonus check (M2PF), and, when nobody dies, one movement pass (the frightened time, the schedule, sounds, drawing, `move_player`, the ghost stage, release, targets with RANDOM, four `move_ghost`).

**Interface.** `game_step(ram, tables, reads, out)` with `HardwareReads` (M1PL, M2PL, M2PF, RANDOM; ADR-0006) and the register log. It returns `StepResult`: `kDone`, or `kIntermission` where the ROM calls `IntermissionSetup`; `finish_intermission(ram)` is what the ROM does after that call returns (F-351, ADR-0009).

**The user decision (F-351).** `IntermissionSetup` is the whole intermission movie and waits for the vertical blank at four places inside one call. The user chose resumable frame steps: each wait point becomes a return, the position is kept in a small resume-state field outside the 16 KB RAM image. The movie itself is translated in a later step.

## 2. How it is checked
The oracle method of Steps 39-44, extended: the simulator takes a map of hardware read values, the vector carries M1PL, M2PL, M2PF and RANDOM in its second field, and a vector stops where the ROM would call `$7200`, which the C++ must report as `kIntermission`. The generator builds eight scenarios (title, labels, board clear, jingle, switch, play with a ghost on the player at distances 0 to 6 on and off the tunnel row, the caught bonus, the death). All 1,000 vectors are equal; 16 mutations in the new code are detected (100 of 100 in all). The value written to HITCLR is not compared (a strobe, F-352).

## 3. Limits
- Random states only; the random states of an unreachable `eaten_count` are excluded (F-354).
- The collision registers are inputs: the platform layer must compute them from the player/missile memory and the playfield (the known risk of Step 37); nothing in the core checks that computation.
- About 45 of the 107 routines remain: the intermission movie, the main loop `$8497`, the interrupt and key handlers, boot, front end.
