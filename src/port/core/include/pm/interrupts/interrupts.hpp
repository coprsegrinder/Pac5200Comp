#pragma once
// Module `interrupts` (proposal of Step 37, docs/architecture.md section 3): The vertical-blank, display-list and
// keyboard handlers (roots $85D1, $85E5, $751C, $854F, $85A2, $85CB). A module may include only itself and modules
// below it in the order of tools/architecture.py (checked by tools/check_layers.py). Stage 74 creates the structure;
// the functions are translated from Stage 77 on.

namespace pm::interrupts {} // namespace pm::interrupts
