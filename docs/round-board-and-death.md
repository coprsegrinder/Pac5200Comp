# Round, board, death and effects of the game step (Stage 77, fifth part)

Tools: `tools/oracle_vectors.py` (20 new generators, 7,590 vectors), `tests/test_game.cpp`, `tools/build_port.py --mutations` (22 new faults). Findings F-345 to F-349, tests T-283 to T-288. Builds on `docs/sprites-and-state.md`.

## 1. What was translated
| Function | Module | ROM | What it does |
|---|---|---|---|
| `copy_master_to_screen`, `save_screen_to_backup_a/b`, `restore_screen_from_backup_a/b`, `clear_sprite_memory`, `copy_palette`, `clear_below_sprite` | `common` | `$9122`, `$9140`, `$915E`, (inline in `$8A33`), `$90FD`, `$9117`, `$9218` | the 1 KB screen copies, the sprite memory clear, the colours, the lower half of the sprite edge clear |
| `init_player_board`, `load_house_waits`, `board_setup`, `new_game_setup`, `set_level_class`, `round_setup`, `draw_level_marks`, `show_start_sprites`, `resume_game` | `session` | `$8E34`, `$8E44`, `$8E18`, `$8E07`, `$98CD`, `$8DBB`, `$8CB1`, `$8D2C`, `$8A33` | the set-up of a game, a board and a round, the level marks, the player switch and the game over (F-347) |
| `draw_pellets`, `update_frightened` | `ghosts` | `$9502`, `$8F5F` | the pellets; the frightened time and the flashing of the ghosts |
| `siren_sound` | `sound` | `$94B0` | the ordinary siren |
| `death_animation_step`, `draw_death` | `death` | `$8E56`, `$8F06` | the death sequence and the dying sprite |

With this step every callee of the game step `$87D3` that belongs to the game is translated; what is left of its callees are the interrupt-side routines. `$87D3` itself reads the collision registers (`HardwareReads`); it is the next step.

## 2. How it is checked
The oracle method of Step 39 with the register log of Step 42. The routines that copy 1 KB images have long vector lines (the writes of the copy), so the nine of them make 110 vectors each (the test requires 100); the generators put sparse non-zero bytes in the sources and targets so that every copy and clear is visible in the whole-image comparison. All 7,590 vectors are equal after one fix (F-346). 84 of 84 source mutations are detected.

## 3. Limits
- Random states only. The two-player paths of `resume_game` are checked with random lives and states, not with a recorded two-player game.
- Not translated: `$87D3` (814 bytes), the interrupt handlers, key handler, boot, front end and intermission routines; about 46 of the 107 routines remain.
