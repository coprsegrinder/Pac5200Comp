# Sprites, tunnel, labels and sound of the game step (Stage 77, fourth part)

Tools: `tools/oracle_vectors.py` (13 new generators, 7,800 vectors), `tests/test_session.cpp`, `tools/build_port.py --mutations` (19 new faults). Findings F-339 to F-344, tests T-278 to T-282. Builds on `docs/ghost-house-and-sound.md`.

## 1. Why these routines
The game step `$87D3` (814 bytes) calls about twenty routines that are not translated. A translation of it can only be checked against the ROM when every callee is translated, so Step 43 works bottom-up: the routines that draw the sprites and keep the small state of the step, which have no callee of their own among the untranslated ones.

## 2. What was translated
| Function | Module | ROM | What it does |
|---|---|---|---|
| `draw_player` | `player` | `$917C` | the mouth image for the direction (a 4-frame animation while he moves, `var_0089`), through the buffer `$0400` to page `$23`, the four collision missiles at X, X+2, X+4, X+6 (F-341) |
| `draw_ghosts` | `ghosts` | `$96FC` | per ghost the image of its direction, the frightened or eyes image by mode, the body pattern flashing with `var_008d`; page `$24 + n`; HPOSP0+n |
| `clear_sprite_edges` | `common` | `$920F` | zeroes two bytes above and two below the image just drawn |
| `toggle_ghost_flash` | `ghosts` | `$8C28` | every 16th pass flips `var_008d` |
| `wrap_sprites_in_tunnel` | `session` | `$8B45`, `$8B54` | in the tunnel row `$74` masks the sprite's 16 rows past X `$C0` or before `$39` and wraps `$CA` to `$2A` and back |
| `update_high_score` | `session` | `$8B23` | copies the score digits into the high score when larger |
| `clear_bonus_cells`, `blink_player_label`, `show_player1_label`, `show_player2_label` | `session` | `$8D6A`, `$8D75`, `$8DAB`, `$8D93` | the bonus score cells and the blinking "1UP"/"2UP" |
| `extra_life_jingle`, `bonus_sound`, `ghost_eaten_sound` | `sound` | `$8BB9`, `$8BEC`, `$905C` | the effects (F-342) |

**The sprite memory is RAM (F-340).** The player/missile pages `$2300-$27FF` lie inside the 16 KB image, so the sprite routines only write RAM and the position registers; the platform layer draws from the RAM image plus the register log.

**Collision registers (F-341).** The missiles beside the player are what the hardware collision registers are computed from. No translated routine reads M1PL, M2PL or M2PF yet; they are in the game step. The risk recorded in Step 37 stands: the platform layer must compute them from the player/missile memory and the maze. This is already the interface of ADR-0006 (`HardwareReads`), so it is not a new decision.

## 3. How it is checked
The oracle method of Step 39 with the register log of Step 42; the generators put random non-zero bytes around the sprite targets so that every clear and every mask is visible. Two faults of the first translation were found by the oracle (F-342). 62 of 62 source mutations are detected.

## 4. Limits
- Random states only.
- Not translated: the game step `$87D3` and `$8A33`, `$8CB1`, `$8D2C`, `$8E18`, `$8E44`, `$8E56`, `$8F5F`, `$8F06`, `$8DBB`, the death routines and the interrupt handlers; about 65 of the 107 routines remain.
