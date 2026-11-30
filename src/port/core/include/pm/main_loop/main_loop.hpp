#pragma once
// Module `main_loop` (proposal of Step 37, docs/architecture.md section 3): The main loop and GameStep (roots $8497,
// $87D3): the orchestrator that calls the game modules once per pass. A module may include only itself and modules
// below it in the order of tools/architecture.py (checked by tools/check_layers.py). Stage 74 creates the structure;
// the functions are translated from Stage 77 on.

namespace pm::main_loop {} // namespace pm::main_loop
