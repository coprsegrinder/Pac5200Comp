#pragma once
// Module `main_loop` (proposal of Step 37, docs/architecture.md section 3): The main loop and GameStep (roots $8497,
// $87D3): the orchestrator that calls the game modules once per pass. A module may include only itself and modules
// below it in the order of tools/architecture.py (checked by tools/check_layers.py). Step 45 translates the game step.
#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::main_loop {

// What a game step asks of its caller.
enum class StepResult : std::uint8_t {
    kDone,
    // The ROM's board-clear sequence reaches `jsr IntermissionSetup` (`$8C8D`): the intermission movie has to run
    // (as resumable frame steps, decided in Step 45) and the caller then calls `finish_intermission`.
    kIntermission,
};

// `$87D3` GameStep: one pass of the game while `title_state` is 0: the player labels, the start jingle, the player
// switch, the board-clear sequence and, in play, the collisions (M1PL and M2PL with the player's missiles, M2PF for the
// bonus), the eating of ghosts, the death sequence and the movement of the player and the four ghosts.
// `reads` are the hardware registers the game reads (ADR-0006): the collision registers and RANDOM.
StepResult game_step(Ram &ram, const Tables &t, const HardwareReads &reads, Output &out);

// What the ROM does after `IntermissionSetup` returns (`$8C90`): the board-clear phase advances.
void finish_intermission(Ram &ram);

// `$850F-$854C`: one pass of the main loop, run when the vertical-blank handler has cleared `FrameWait` (the ROM polls
// it at `MainLoop`, `$850B`): re-arms `FrameWait`, selects the firmware font, skips everything but silence while
// paused, updates the high score, advances `pass_counter` and runs the title step or the game step. Returns
// `kIntermission` when the game step asks for the intermission; the caller runs the intermission frames, calls
// `finish_intermission` and then `finish_pass`.
StepResult main_pass(Ram &ram, const Tables &t, const HardwareReads &reads, Output &out);

// `$8545-$854C`: what the pass does after the game step: the sprites in the tunnel row are clipped and wrapped unless
// an eaten ghost's pause runs.
void finish_pass(Ram &ram);

// Where `start_game` continues.
struct StartResume {
    std::uint8_t point = 0; // 0: not running, 1: after the wait at `$84CF`
};

// `$8497` (entered by the START key and at the end of the start-up): clears the game variables, silences, copies the
// maze to the screen and both backups, sets the display-list colours; with the title state 0 it waits one frame
// (`kWaiting`, resume with `point` 1), points the display list at the game screen, runs `RoundSetup` and
// `NewGameSetup`, shows the score line of one or two players and starts the title run (`var_0024` = 2). Ends by arming
// `FrameWait` for the main loop (`kDone`).
enum class StartStatus : std::uint8_t { kWaiting, kDone };
StartStatus start_game(Ram &ram, const Tables &t, StartResume &resume, Output &out);

} // namespace pm::main_loop
