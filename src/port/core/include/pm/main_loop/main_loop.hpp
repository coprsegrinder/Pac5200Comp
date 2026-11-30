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

} // namespace pm::main_loop
