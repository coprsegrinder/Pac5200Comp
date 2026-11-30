#!/usr/bin/env python3
"""Oracle vectors for the C++ core (Stages 75-76): the ROM's own routines run in the simulator on random inputs.

Each vector is one line of a local text file (analysis/step39/vectors.txt; derived from the ROM, never committed):

    name ; cmp ; A,X,Y in ; pokes (addr:value ...) ; A,X,Y,N,Z out ; writes (addr:value ...) ; stopped-at

The C++ test builds a RAM image from zeros plus the pokes, calls its translation of the routine, and requires the registers named in
`cmp` and the **whole RAM image** (pokes overlaid with the routine's writes) to be equal.  The routines and what they are:

  speed_step $99D6, speed_accumulate $99E2, step_object $98E3, junction_directions $93CF, steer_ghost $97B4,
  update_ghost_stage $9921, add_score $935C (stopped where it would jump to $8D36); Step 40: move_ghost $9972,
  move_ghost_to_target $99B1, update_phase $985B, update_ghost_targets $9A06 (A in = the RANDOM value the routine reads);
  Step 41: draw_lives $8D36, add_score_full $935C (to the end, through $8D36), eat_dot $9224, move_player $7000;
  Step 42: house_exit $9633, house_exit_right $9667, house_exit_left $9671, eyes_return $967B, release_ghosts $96AB,
  update_ghost_states $95A8, blink_pellets $94F7, update_bonus $9538, power_pellet_sound $8FEA, eyes_sound $903F,
  eating_sound $90C8, silence_sound $90F2. Step 43: clear_sprite_edges $920F, draw_player $917C, draw_ghosts $96FC, toggle_ghost_flash $8C28, clear_bonus_cells $8D6A,
  blink_player_label $8D75, show_player2_label $8D93, show_player1_label $8DAB, update_high_score $8B23,
  wrap_sprites_in_tunnel $8B45, extra_life_jingle $8BB9, bonus_sound $8BEC, ghost_eaten_sound $905C.
  Step 44: copy_master_to_screen $9122, save_screen_to_backup_a $9140, save_screen_to_backup_b $915E, clear_sprite_memory $90FD, copy_palette $9117,
  clear_below_sprite $9218, init_player_board $8E34, load_house_waits $8E44, set_level_class $98CD, new_game_setup $8E07, board_setup $8E18,
  round_setup $8DBB, draw_level_marks $8CB1, show_start_sprites $8D2C, resume_game $8A33, siren_sound $94B0, draw_pellets $9502,
  update_frightened $8F5F, death_animation_step $8E56, draw_death $8F06 (the nine with long lines make 110 vectors).
  Step 45: game_step $87D3 (the collision registers and RANDOM in the cmp field; stopped where it would call IntermissionSetup $7200).
  Step 47: vertical_blank $85D1, key_event $85E5, dli_game $854F, dli_title $85A2, dli_intermission $751C, main_pass $850F (to MainLoop $850B or
  IntermissionSetup $7200), title_step $8719, title_setup $8665, clear_scores_one_player $8696, clear_scores_two_players $86B2, easter_egg $9786,
  start_game $8497 as a chain (wait at $84CF).
  Step 48: boot_cold $8386 and boot_warm $8391 (stopped where the ROM falls into $8497).
  Step 46: intermission_chain: IntermissionSetup $7200 as a chain of frames, one vector per wait point $7228, $72A9, $73A6, $73B4 (X in = the resume
  point, cmp = start or chain, stopped = the wait head the frame ended at, 0 at the final rts).
  The optional eighth field lists the hardware register writes (address:value).

Also writes `tables.txt` (start address, size, hex bytes) for every table of analysis/db/tables.csv: the independent source of the
addresses used by `include/pm/tables.hpp`.

Usage: python -I tools/oracle_vectors.py [--write] [--count N] [--seed S]     (without --write: print the numbers only)
"""
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sim6502 as S  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = open(os.path.join(ROOT, "Pac-Man.a52"), "rb").read()
OUT = os.path.join(ROOT, "analysis", "step39")


def rb(a):
    return ROM[a - 0x6000]


def fmt(d):
    return " ".join("%04X:%02X" % (a, v) for a, v in sorted(d.items()))


def run_case(name, cmp, entry, regs, pokes, stop_at=None, hw=0, hw_map=None):
    res = S.run(ROM, entry, regs, {}, dict(pokes), hw_value=hw, max_steps=40000, stop_at=stop_at, hw_map=hw_map)
    out = res.regs
    stopped = res.stopped_at if res.stopped_at is not None else 0
    line = "%s;%s;%02X,%02X,%02X;%s;%02X,%02X,%02X,%d,%d;%s;%04X" % (
        name, cmp, regs["A"], regs["X"], regs["Y"], fmt(pokes), out["A"], out["X"], out["Y"], out["N"], out["Z"], fmt(res.writes), stopped)
    if res.hw_writes:                       # an eighth field, only when the routine writes hardware registers (Step 42)
        line += ";" + " ".join("%04X:%02X" % (a, v) for a, v in res.hw_writes)
    return line


def speed_step(rng):
    x = rng.randrange(5)
    yi = rng.randrange(7)
    speed = rng.choice(list(range(0, 9)) * 2 + list(range(0xF8, 0x100)) * 2 + [rng.randrange(256)])
    pokes = {0x57 + i: rng.choice([0, 1, 2, 3, 0xFE, 0xFF, rng.randrange(256)]) for i in range(7)}
    pokes[0x57 + yi] = speed
    pokes[0x8E + x] = rng.randrange(256)
    return run_case("speed_step", "Y,N", 0x99D6, {"A": rng.randrange(256), "X": x, "Y": yi}, pokes)


def speed_accumulate(rng):
    x = rng.randrange(5)
    mag = rng.choice(list(range(0, 9)) * 2 + [rng.randrange(256)])
    pokes = {0xE4: rng.choice([0, 0x80, rng.randrange(256)]), 0x8E + x: rng.randrange(256)}
    return run_case("speed_accumulate", "Y,N", 0x99E2, {"A": mag, "X": x, "Y": rng.randrange(256)}, pokes)


def step_object(rng):
    obj = rng.randrange(5)
    pokes = {0x68 + obj: rng.randrange(256), 0x63 + obj: rng.randrange(256), 0x6D + obj: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)]),
             0x4E + obj: rng.choice([0, 0xFF, rng.randrange(256)]), 0x8C: rng.choice([0, 0, 1, rng.randrange(256)])}
    return run_case("step_object", "", 0x98E3, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)


def junction_directions(rng):
    obj = rng.randrange(5)
    gy = [rb(0x9BC6 + i) for i in range(10)]
    gx = [rb(0x9BD0 + i) for i in range(10)]
    y = rng.choice(gy) if rng.random() < 0.8 else rng.randrange(256)
    x = rng.choice(gx) if rng.random() < 0.8 else rng.randrange(256)
    pokes = {0x63 + obj: y, 0x68 + obj: x, 0xAC + (obj & 3): rng.choice([0x02, 0x82, 0x00, 0x01, rng.randrange(256)]), 0x32: rng.randrange(256)}
    return run_case("junction_directions", "A,Z", 0x93CF, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)


def steer_ghost(rng):
    obj = rng.randrange(4)
    x, y, tx, ty = (rng.randrange(256) for _ in range(4))
    r = rng.random()
    if r < 0.25:
        tx = x
    elif r < 0.5:
        ty = y
    elif r < 0.6:
        tx, ty = x, y
    elif r < 0.75:
        tx, ty = (x + rng.randrange(-3, 4)) & 0xFF, (y + rng.randrange(-3, 4)) & 0xFF
    pokes = {0x68 + obj: x, 0x63 + obj: y, 0xA0 + obj: tx, 0xA4 + obj: ty, 0xAC + obj: rng.choice([0x02, 0x82, 0x00, 0x80, rng.randrange(256)]),
             0x6D + obj: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)]), 0x32: rng.choice([rng.randrange(16), rng.randrange(256)]),
             0xB4 + obj: rng.randrange(256), 0xB8 + obj: rng.randrange(256), 0xE4: rng.randrange(256)}
    return run_case("steer_ghost", "A", 0x97B4, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)


def update_ghost_stage(rng):
    p = rng.choice([0, 1, 0, 1, rng.randrange(4)])
    pokes = {0x33: p, 0x3C + p: rng.randrange(256), 0x3E + p: rng.choice([0, 0, 0, 1, rng.randrange(256)]),
             0x38 + p: rng.choice(list(range(0, 21)) + [rng.randrange(256)]), 0xE2: rng.randrange(256), 0x7A: rng.randrange(256)}
    # dots eaten near the thresholds of the level
    lv = min(pokes[0x38 + p], 0x0E)
    if rng.random() < 0.6 and pokes[0x3E + p] == 0:
        pokes[0x3C + p] = (rb(0x9954 + lv) + rng.choice([-1, 0, 1]) if rng.random() < 0.5 else rb(0x9963 + lv) + rng.choice([-1, 0, 1])) & 0xFF
    return run_case("update_ghost_stage", "", 0x9921, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def add_score(rng):
    player = rng.choice([0, 1])
    base = 0x2000 + (0x2A if player == 0 else 0x47)
    pokes = {0x33: player, 0x78: rng.randrange(256), 0x34 + player: rng.randrange(4), 0x36 + player: rng.choice([0, 0, 1])}
    if rng.random() < 0.7:
        v = rng.choice([rng.randrange(1000000), rng.randrange(9000, 10100), rng.randrange(100)])
        digits = [(v // 10 ** (5 - i)) % 10 for i in range(6)]
        lead = True
        for i, dg in enumerate(digits):
            if lead and dg == 0 and i < 5:
                code = 0
            else:
                lead = False
                code = 0x10 + dg
            pokes[base + i] = code
    else:
        for i in range(6):
            pokes[base + i] = rng.choice([0, 0x10 + rng.randrange(10)])
    for i in range(6):
        pokes[0x72 + i] = rng.choice([0, 0, rng.randrange(10)]) if rng.random() < 0.7 else rng.randrange(10)
    other = 0x2000 + (0x47 if player == 0 else 0x2A)
    for i in range(6):
        pokes[other + i] = rng.choice([0, 0x10 + rng.randrange(10)])
    pokes[0xE8] = rng.randrange(256)
    pokes[0xE9] = rng.randrange(256)
    pokes[0x2000 + 0x29] = rng.choice([0, 0x10 + rng.randrange(10)])
    return run_case("add_score", "", 0x935C, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes, stop_at={0x8D36})


def ghost_position(rng):
    """A (y, x) for a ghost: often on the junction grid or at the tunnel's edge, else anywhere."""
    r = rng.random()
    if r < 0.35:
        return rng.choice([rb(0x9BC6 + i) for i in range(10)]), rng.choice([rb(0x9BD0 + i) for i in range(10)])
    if r < 0.6:
        return 0x74, rng.choice([0x50, 0x51, 0x52, 0x53, 0xA5, 0xA6, 0xA7, 0xA8, rng.randrange(256)])
    return rng.randrange(256), rng.randrange(256)


def ghost_pokes(rng, obj):
    y, x = ghost_position(rng)
    pokes = {0x63 + obj: y, 0x68 + obj: x, 0x6D + obj: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)]),
             0xAC + obj: rng.choice([0x02, 0x82, 0x02, 0x82, 0x00, 0x01, 0x80, rng.randrange(256)]),
             0xA0 + obj: rng.randrange(256), 0xA4 + obj: rng.randrange(256), 0x8E + obj: rng.randrange(256),
             0x4E + obj: rng.choice([0, 0xFF]), 0x8C: rng.choice([0, 0, 0, 1]), 0xE2: rng.choice([2, 3, 4, rng.randrange(7)]),
             0x32: rng.randrange(256), 0xE4: rng.randrange(256), 0xE5: rng.randrange(256),
             0xB4 + obj: rng.randrange(256), 0xB8 + obj: rng.randrange(256)}
    for i in range(7):
        pokes[0x57 + i] = rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xFE, 0xF8, rng.randrange(256)])
    return pokes


def move_ghost(rng):
    obj = rng.randrange(4)
    return run_case("move_ghost", "", 0x9972, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, ghost_pokes(rng, obj))


def move_ghost_to_target(rng):
    obj = rng.randrange(4)
    pokes = ghost_pokes(rng, obj)
    if rng.random() < 0.3:
        pokes[0xA4 + obj] = pokes[0x63 + obj]          # the target's row equals the ghost's
        if rng.random() < 0.5:
            pokes[0xA0 + obj] = pokes[0x68 + obj]      # and the column: already there
    return run_case("move_ghost_to_target", "", 0x99B1, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)


def update_phase(rng):
    cls = rng.choice([0, 1, 2, 3, 0, 1, 2, 3, rng.randrange(256)])
    pokes = {0xE6: cls, 0xE0: rng.choice([0x3B, 0x3B, 0x3B, 0x3C, 0, rng.randrange(256)]), 0xE7: rng.randrange(2)}
    group = rng.randrange(7)
    # the second just before one of the table's seconds, so that the increment hits it
    pokes[0xE1] = rng.choice([(rb(0x98B1 + group * 4 + cls) - 1) & 0xFF, (rb(0x98B1 + group * 4 + cls) - 1) & 0xFF, rng.randrange(256), rng.randrange(0x80)])
    for i in range(4):
        pokes[0xAC + i] = rng.choice([0x02, 0x02, 0x82, 0x00, rng.randrange(256)])
        pokes[0x6D + i] = rng.choice([1, 2, 4, 8, 0, rng.randrange(256)])
    return run_case("update_phase", "", 0x985B, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def update_ghost_targets(rng):
    rnd = rng.randrange(256)
    pokes = {0xDE: rng.randrange(256), 0xE7: rng.choice([0, 1, 1, 1]), 0x6D + 4: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)])}
    for i in range(4):
        pokes[0xAC + i] = rng.choice([0x02, 0x02, 0x82, 0x00, rng.randrange(256)])
        pokes[0xA0 + i] = rng.randrange(256)
        pokes[0xA4 + i] = rng.randrange(256)
    px, py = rng.randrange(256), rng.randrange(256)
    pokes[0x68 + 4], pokes[0x63 + 4] = px, py
    for i in range(4):
        # ghosts near the player (within the 0x50 limit and just around it), at the player, and anywhere
        r = rng.random()
        if r < 0.4:
            pokes[0x68 + i], pokes[0x63 + i] = (px + rng.randrange(-0x55, 0x56)) & 0xFF, (py + rng.randrange(-0x55, 0x56)) & 0xFF
        elif r < 0.5:
            pokes[0x68 + i], pokes[0x63 + i] = px, py
        else:
            pokes[0x68 + i], pokes[0x63 + i] = rng.randrange(256), rng.randrange(256)
    if rng.random() < 0.35:
        # the fourth ghost in the chase phase, with a distance on one axis at the limit $50 (one below, at, one above)
        pokes[0xDE] = rng.choice([6, 14, 0x16, 0xF6])
        pokes[0xE7] = 1
        pokes[0xAC + 3] = 0x02
        d_limit = rng.choice([0x4F, 0x50, 0x51])
        d_other = rng.choice([0, 0x10, 0x4F, 0x50, 0x51])
        sign = rng.choice([-1, 1])
        if rng.random() < 0.5:
            pokes[0x68 + 3], pokes[0x63 + 3] = (px + sign * d_limit) & 0xFF, (py + sign * d_other) & 0xFF
        else:
            pokes[0x68 + 3], pokes[0x63 + 3] = (px + sign * d_other) & 0xFF, (py + sign * d_limit) & 0xFF
    return run_case("update_ghost_targets", "", 0x9A06, {"A": rnd, "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes, hw=rnd)


def score_state(rng, player):
    """Pokes of a valid score line (six screen-code digits, leading zeros blank) of `player` and a valid ScoreAdd."""
    base = 0x2000 + (0x2A if player == 0 else 0x47)
    pokes = {}
    v = rng.choice([rng.randrange(1000000), rng.randrange(9000, 10100), rng.randrange(100), rng.randrange(9900, 10000)])
    digits = [(v // 10 ** (5 - i)) % 10 for i in range(6)]
    lead = True
    for i, dg in enumerate(digits):
        if lead and dg == 0 and i < 5:
            code = 0
        else:
            lead = False
            code = 0x10 + dg
        pokes[base + i] = code
    for i in range(6):
        pokes[0x72 + i] = rng.choice([0, 0, rng.randrange(10)])
    other = 0x2000 + (0x47 if player == 0 else 0x2A)
    for i in range(6):
        pokes[other + i] = rng.choice([0, 0x10 + rng.randrange(10)])
    pokes[0x2000 + 0x29] = rng.choice([0, 0x10 + rng.randrange(10)])
    return pokes


def draw_lives(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x34 + p: rng.choice([0, 1, 2, 3, 4, 5, rng.randrange(256)])}
    for k in (0x374, 0x376, 0x378):
        pokes[0x0C00 + k] = rng.randrange(256)
    return run_case("draw_lives", "", 0x8D36, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def add_score_full(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x34 + p: rng.randrange(5), 0x36 + p: rng.choice([0, 0, 1]), 0x78: rng.randrange(256), 0xE8: rng.randrange(256), 0xE9: rng.randrange(256)}
    pokes.update(score_state(rng, p))
    for k in (0x374, 0x376, 0x378):
        pokes[0x0C00 + k] = rng.randrange(256)
    return run_case("add_score_full", "", 0x935C, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def player_cell(rng):
    """(row, column) of a maze cell and the player position (Y, X) that stands in the middle of its tile."""
    row, col = rng.randrange(23), rng.randrange(40)
    return row, col, 8 * (row + 4) + 4, 4 * (col + 11) + 2


PELLET_SPOTS = [(0x3C, 0x3A), (0x3C, 0xBE), (0xA4, 0x3A), (0xA4, 0xBE)]


def eating_pokes(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x34 + p: rng.randrange(5), 0x36 + p: rng.choice([0, 0, 1]), 0x38 + p: rng.choice([0, 1, 5, 17, 18, 19, 20, rng.randrange(256)]),
             0x3A + p: rng.choice([0x0F, 0x0F, rng.randrange(16), rng.randrange(256)]), 0x78: rng.randrange(256), 0xE4: rng.randrange(256),
             0xE8: rng.randrange(256), 0xE9: rng.randrange(256), 0x32: rng.randrange(256), 0xD2: rng.randrange(256), 0xD3: rng.randrange(256),
             0xD4: rng.choice([0, 1, rng.randrange(256)]), 0xDA: rng.randrange(256), 0xC7: rng.randrange(256), 0xDB: rng.randrange(256),
             0xDF: rng.randrange(256), 0x87: rng.randrange(256), 0x2E: rng.choice([0, 0, 1]), 0x5E: rng.randrange(256), 0x5F: rng.randrange(256)}
    pokes[0x3C + p] = rng.choice([0, 3, 4, 0xFF, 0xFE, rng.randrange(256)])
    pokes[0x3E + p] = rng.choice([0, 0, 1, 1, rng.randrange(256)])
    for i in range(4):
        pokes[0xAC + i] = rng.choice([0x02, 0x82, 0x00, 0x40, 0x42, 0xC2, 0x04, 0x06, 0x80, 0x08, rng.randrange(256)])
        pokes[0x6D + i] = rng.choice([1, 2, 4, 8, 0, rng.randrange(256)])
    pokes.update(score_state(rng, p))
    for k in (0x374, 0x376, 0x378):
        pokes[0x0C00 + k] = rng.randrange(256)
    return p, pokes


def eat_dot(rng):
    p, pokes = eating_pokes(rng)
    r = rng.random()
    if r < 0.3:
        y, x = rng.choice(PELLET_SPOTS)
        row, col = (y >> 3) - 4, (x >> 2) - 11
    elif r < 0.8:
        row, col, y, x = player_cell(rng)
    else:                                   # not in the middle of a tile
        row, col, y, x = player_cell(rng)
        y += rng.choice([0, 1, 2, 3, 4, 5, 6, 7]) if rng.random() < 0.5 else 0
        x += rng.choice([0, 1, 2, 3]) if rng.random() < 0.5 else 0
    pokes[0x63 + 4], pokes[0x68 + 4] = y & 0xFF, x & 0xFF
    cell = 0x0C00 + 40 * row + col
    pokes[cell] = rng.choice([1, 1, 1, 0, 2, rng.randrange(256)])
    for k in range(-2, 3):                  # neighbours
        pokes.setdefault(cell + k, rng.choice([0, 1, 2]))
    return run_case("eat_dot", "", 0x9224, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def pot_value(rng):
    return rng.choice([rng.randrange(0x40), rng.randrange(0x40, 0xA0), rng.randrange(0xA0, 0x100), 0x3F, 0x40, 0x9F, 0xA0, 0, 0xFF, 0x7F])


def move_player(rng):
    p, pokes = eating_pokes(rng)
    for i in range(8):
        pokes[0x11 + i] = pot_value(rng)
    px = 0x11 + 2 * p
    if rng.random() < 0.3:                  # related pots: the 5-pixel margins of the direction rule
        a = pot_value(rng)
        pokes[px] = a
        pokes[px + 1] = rng.choice([(a + d) & 0xFF for d in (-6, -5, -4, -1, 0, 1, 4, 5, 6)] + [(0xC8 - a + d) & 0xFF for d in (-6, -5, -4, 0, 4, 5, 6)])
    pokes[0xEE] = rng.choice([0, 1, 2, 4, 8, rng.randrange(256)])
    pokes[0xEF] = rng.randrange(256)
    for i in range(4):
        pokes[0xEA + i] = rng.randrange(256)
    pokes[0x88] = rng.choice([0, 0, 0, 0, 0x80, rng.randrange(256)])
    pokes[0x87] = rng.choice([0, 0, 0, 1, 2])
    pokes[0xDB] = rng.choice([0, 0, 5])
    pokes[0xE3] = rng.randrange(256)
    pokes[0x86] = rng.randrange(256)
    pokes[0x4E + 4] = rng.choice([0, 0xFF])
    pokes[0x8E + 4] = rng.randrange(256)
    pokes[0x8C] = rng.choice([0, 1])
    for i in range(7):
        pokes[0x57 + i] = rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xFE, 0xF8, rng.randrange(256)])
    pokes[0x6D + 4] = rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)])
    r = rng.random()
    if r < 0.45:                            # on the junction grid
        y, x = rng.choice([rb(0x9BC6 + i) for i in range(10)]), rng.choice([rb(0x9BD0 + i) for i in range(10)])
    elif r < 0.75:                          # in the middle of a tile: eats
        row, col, y, x = player_cell(rng)
        pokes[0x0C00 + 40 * row + col] = rng.choice([1, 1, 0, 2])
        for k in range(-3, 4):
            pokes.setdefault(0x0C00 + 40 * row + col + k, rng.choice([0, 1, 2]))
    elif r < 0.85:
        y, x = rng.choice(PELLET_SPOTS)
    else:
        y, x = rng.randrange(0x24, 0xCD), rng.randrange(0x2E, 0xC9)
    pokes[0x63 + 4], pokes[0x68 + 4] = y, x
    return run_case("move_player", "", 0x7000, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def house_pokes(rng, objects):
    """Pokes for the house and eyes routines: the movement state of every ghost plus house positions, modes and waits."""
    pokes = {}
    for i in range(4):
        pokes.update(ghost_pokes(rng, i))
    for i in objects:
        pokes[0xAC + i] = rng.choice([0x00, 0x80, 0x02, 0x82, 0x04, 0x06, 0x40, 0x44, 0x46, 0xC6, 0x42, 0x0C, rng.randrange(256)])
        pokes[0x63 + i] = rng.choice([0x64, 0x64, 0x70, 0x74, 0x74, 0x78, rng.randrange(256)])
        pokes[0x68 + i] = rng.choice([0x7C, 0x7C, 0x70, 0x88, 0x6F, 0x71, 0x87, 0x89, rng.randrange(256)])
        pokes[0x6D + i] = rng.choice([1, 2, 4, 8, 1, 4, rng.randrange(256)])
        pokes[0xA8 + i] = rng.choice([0, 0, 1, 2, rng.randrange(256)])
    for i in range(4):
        pokes[0x08 + i] = rng.randrange(256)
    pokes[0xC6] = rng.choice([0, 1, 2, 3, 0xFF, rng.randrange(256)])
    pokes[0xC3] = rng.choice([0, 0, 1])
    pokes[0xD0] = rng.randrange(256)
    pokes[0xD1] = rng.choice([0, 0x0C, 0x17, 0x18, rng.randrange(256)])
    pokes[0xDE] = rng.randrange(256)
    return pokes


def house_case(name, entry):
    def case(rng):
        obj = rng.randrange(4)
        pokes = house_pokes(rng, [obj])
        return run_case(name, "", entry, {"A": rng.randrange(256), "X": obj, "Y": rng.randrange(256)}, pokes)
    case.__name__ = name
    return case


house_exit = house_case("house_exit", 0x9633)
house_exit_right = house_case("house_exit_right", 0x9667)
house_exit_left = house_case("house_exit_left", 0x9671)
eyes_return = house_case("eyes_return", 0x967B)


def release_ghosts(rng):
    pokes = house_pokes(rng, [0, 1, 2, 3])
    for i in range(4):
        pokes[0xAC + i] = rng.choice([0x00, 0x00, 0x80, 0x02, 0x40, rng.randrange(256)])
    return run_case("release_ghosts", "", 0x96AB, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def update_ghost_states(rng):
    pokes = house_pokes(rng, [0, 1, 2, 3])
    for i in range(4):
        pokes[0xAC + i] = rng.choice([0x40, 0x44, 0x46, 0x4C, 0x04, 0x06, 0x02, 0x00, 0xC6, 0x42, rng.randrange(256)])
        if rng.random() < 0.4:
            pokes[0x68 + i], pokes[0x63 + i] = 0x7C, 0x64
    pokes[0xDE] = rng.choice([0, 4, 8, 1, 2, rng.randrange(256)])
    return run_case("update_ghost_states", "", 0x95A8, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def blink_pellets(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x3A + p: rng.choice([0x0F, rng.randrange(16), rng.randrange(256)]), 0xDE: rng.choice([0, 8, 16, 24, 1, 7, rng.randrange(256)]),
             0x32: rng.randrange(256)}
    for k in (0x7B, 0x9C, 0x283, 0x2A4):
        pokes[0x0C00 + k] = rng.choice([0, 1, 2])
    return run_case("blink_pellets", "", 0x94F7, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def update_bonus(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x3C + p: rng.choice([0x50, 0xA0, 0x4F, 0x51, 0x9F, 0xA1, rng.randrange(256)]), 0x48 + p: rng.choice([0, 1, 2, rng.randrange(256)]),
             0x38 + p: rng.choice([0, 5, 11, 12, 13, 20, rng.randrange(256)]), 0x7D: rng.choice([0, 1, rng.randrange(256)]),
             0x7B: rng.choice([0, 1, 2, 0xC0, rng.randrange(256)]), 0x7C: rng.choice([0, 1, 2, rng.randrange(256)]),
             0x7F: rng.choice([0, 0, 1, rng.randrange(256)]), 0x80: rng.choice([0, 1, rng.randrange(256)])}
    for k in range(0x1F1, 0x1F5 + 1):
        pokes[0x0C00 + k] = rng.randrange(256)
    return run_case("update_bonus", "", 0x9538, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def power_pellet_sound(rng):
    pokes = {0xC2: rng.choice([0, 0, 1]), 0xBF: rng.choice([0x40, 0x90, 0x50, 0x80, rng.randrange(256)]), 0xC0: rng.choice([1, 2, 1, 2, rng.randrange(256)]),
             0xC1: rng.choice([3, 4, 5, rng.randrange(256)])}
    return run_case("power_pellet_sound", "", 0x8FEA, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def eyes_sound(rng):
    pokes = {0xD1: rng.choice([0, 0x0C, 0x0D, 0x16, 0x17, 0x18, rng.randrange(256)])}
    return run_case("eyes_sound", "", 0x903F, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def eating_sound(rng):
    pokes = {0xD2: rng.choice([0, 1, 1, 1, rng.randrange(256)]), 0xD3: rng.choice([0, 1, 2, 3, 4, 5, 6, rng.randrange(7)]), 0xD4: rng.choice([0, 1, rng.randrange(256)])}
    return run_case("eating_sound", "", 0x90C8, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def silence_sound(rng):
    return run_case("silence_sound", "", 0x90F2, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": rng.randrange(256)}, {})


def pm_fill(rng, pokes, base, length, p=0.5):
    """Random nonzero bytes in a stretch of player/missile memory (so that clears are visible)."""
    for k in range(length):
        if rng.random() < p:
            pokes[base + k] = rng.randrange(1, 256)


def regs(rng, x=None):
    return {"A": rng.randrange(256), "X": rng.randrange(256) if x is None else x, "Y": rng.randrange(256)}


def clear_sprite_edges(rng):
    hi, lo = rng.randrange(0x23, 0x28), rng.randrange(256)
    pokes = {0x46: lo, 0x47: hi}
    pm_fill(rng, pokes, (hi << 8) + lo - 4 if lo >= 4 else (hi << 8), 0x18, 0.8)
    for k in (-2, -1, 0x10, 0x11):
        pokes.setdefault(((hi << 8 | lo) + k) if k >= 0 else ((hi << 8) | ((lo + k) & 0xFF)), rng.randrange(1, 256))
    return run_case("clear_sprite_edges", "", 0x920F, regs(rng), pokes)


def draw_player(rng):
    y, x = rng.randrange(0x24, 0xCD), rng.randrange(256)
    pokes = {0x6D + 4: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)]), 0xE3: rng.choice([0, 1, 1]), 0x89: rng.choice([0, 1, 2, 3, 4, rng.randrange(256)]),
             0x63 + 4: y, 0x68 + 4: x}
    for k in range(32):
        pokes[0x400 + k] = rng.randrange(256)
    pm_fill(rng, pokes, 0x2300 + y - 4 if y >= 4 else 0x2300, 0x28, 0.6)
    return run_case("draw_player", "", 0x917C, regs(rng), pokes)


def draw_ghosts(rng):
    pokes = {0x8D: rng.choice([0, 1, rng.randrange(256)])}
    for i in range(4):
        y, x = rng.randrange(0x24, 0xCD), rng.randrange(256)
        pokes.update({0x6D + i: rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8, rng.randrange(256)]), 0xAC + i: rng.choice([0, 2, 0x82, 0x42, 0x44, 0x80, 0xC2, rng.randrange(256)]),
                      0x63 + i: y, 0x68 + i: x})
        pm_fill(rng, pokes, 0x2400 + 0x100 * i + y - 4 if y >= 4 else 0x2400 + 0x100 * i, 0x28, 0.4)
    for k in range(32):
        pokes[0x400 + k] = rng.randrange(256)
    return run_case("draw_ghosts", "", 0x96FC, regs(rng), pokes)


def toggle_ghost_flash(rng):
    return run_case("toggle_ghost_flash", "", 0x8C28, regs(rng), {0xDE: rng.choice([0, 16, 32, 1, 15, rng.randrange(256)]), 0x8D: rng.choice([0, 1, rng.randrange(256)])})


def clear_bonus_cells(rng):
    pokes = {0x0C00 + 0x1ED + k: rng.randrange(256) for k in range(-1, 15)}
    return run_case("clear_bonus_cells", "", 0x8D6A, regs(rng), pokes)


def blink_player_label(rng):
    pokes = {0xDE: rng.choice([0, 16, 32, 1, 15, rng.randrange(256)]), 0xD8: rng.choice([0, 1, rng.randrange(256)]), 0x33: rng.randrange(2)}
    for k in (0x04, 0x05, 0x06, 0x21, 0x22, 0x23):
        pokes[0x2000 + k] = rng.randrange(256)
    return run_case("blink_player_label", "", 0x8D75, regs(rng), pokes)


def show_player_label(entry, name):
    def case(rng):
        pokes = {0x2000 + k: rng.randrange(256) for k in (0x04, 0x05, 0x06, 0x21, 0x22, 0x23)}
        return run_case(name, "", entry, regs(rng), pokes)
    case.__name__ = name
    return case


show_player2_label = show_player_label(0x8D93, "show_player2_label")
show_player1_label = show_player_label(0x8DAB, "show_player1_label")


def update_high_score(rng):
    x = rng.choice([0x2A, 0x47, 0x2A, 0x47, rng.randrange(256)])
    pokes = {}
    prefix = rng.randrange(7)
    for k in range(6):
        v = rng.choice([0, 0x10 + rng.randrange(10)])
        pokes[0x2000 + x + k] = v
        pokes[0x2039 + k] = v if k < prefix else rng.choice([0, 0x10 + rng.randrange(10), v])
    return run_case("update_high_score", "", 0x8B23, regs(rng, x), pokes)


def wrap_sprites_in_tunnel(rng):
    pokes = {}
    for i in range(5):
        y = rng.choice([0x74, 0x74, 0x74, rng.randrange(256)])
        x = rng.choice([0xBF, 0xC0, 0xC1, 0xC8, 0xC9, 0xCA, 0xCB, 0xFF, 0x38, 0x39, 0x3A, 0x2A, 0x2B, 0x29, 0x30, 0x20, 0x00, rng.randrange(256)])
        pokes[0x63 + i], pokes[0x68 + i] = y, x
        pokes[0x6D + i] = rng.choice([0, 1, 2, 4, 8, 4, 8, rng.randrange(256)])
        page = (0x23 if i == 4 else 0x24 + i) << 8
        pm_fill(rng, pokes, page + 0x70, 0x20, 0.9)
    return run_case("wrap_sprites_in_tunnel", "", 0x8B45, regs(rng), pokes)


def extra_life_jingle(rng):
    pokes = {0xE8: rng.choice([0, 1, 2, 0x79, rng.randrange(256)]), 0xE9: rng.choice([0, 5, 0x0A, 0x0B, rng.randrange(256) if rng.random() < 0.3 else 0])}
    return run_case("extra_life_jingle", "", 0x8BB9, regs(rng), pokes)


def bonus_sound(rng):
    pokes = {0xD5: rng.choice([0, 1, 3, 6, 7, 8, 9, 10, rng.randrange(256)]), 0xD6: rng.choice([0x78, 0x79, 0x7D, 0xB4, 0xAF, 0xB0, rng.randrange(256)])}
    return run_case("bonus_sound", "", 0x8BEC, regs(rng), pokes)


def ghost_eaten_sound(rng):
    pokes = {0xC4: rng.choice([1, 2, 1, 0, rng.randrange(256)]), 0xC5: rng.choice([0x14, 0x18, 0x84, 0x50, 0x13, rng.randrange(256)]), 0xC3: 1, 0x85: rng.randrange(256),
             0x42: rng.randrange(256), 0x43: rng.randrange(0x23, 0x28), 0xC6: rng.randrange(256), 0x0F: rng.randrange(256)}
    for i in range(4):
        pokes[0x08 + i] = rng.choice([0xDC, 0x0C, 0x44, rng.randrange(256)])
    base = (pokes[0x43] << 8) + pokes[0x42]
    pm_fill(rng, pokes, base, 0x10, 0.7)
    return run_case("ghost_eaten_sound", "", 0x905C, regs(rng), pokes)


def sparse(rng, pokes, base, length, n):
    """n random nonzero bytes in a stretch of memory (a whole-image comparison sees every copy and clear)."""
    for _ in range(n):
        pokes[base + rng.randrange(length)] = rng.randrange(1, 256)


def simple(name, entry, make, x=None):
    def case(rng):
        pokes = make(rng)
        return run_case(name, "", entry, regs(rng, x), pokes)
    case.__name__ = name
    return case


def make_copy_master(rng):
    p = {}
    sparse(rng, p, 0x0800, 1024, 60)
    sparse(rng, p, 0x0C00, 1024, 30)
    return p


def make_save(rng):
    p = {}
    sparse(rng, p, 0x0C00, 1024, 60)
    sparse(rng, p, 0x1000, 2048, 30)
    return p


def make_clear_sprite_memory(rng):
    p = {}
    sparse(rng, p, 0x2300, 0x500, 80)
    sparse(rng, p, 0x2200, 0x100, 5)
    sparse(rng, p, 0x2800, 0x100, 5)
    return p


def make_palette(rng):
    return {0x08 + i: rng.randrange(256) for i in range(8)}


def make_clear_below(rng):
    hi, lo = rng.randrange(0x23, 0x28), rng.randrange(256)
    p = {0x46: lo, 0x47: hi}
    for k in range(-3, 2):
        p[(hi << 8) | ((lo + k) & 0xFF)] = rng.randrange(1, 256)
    return p


copy_master_to_screen = simple("copy_master_to_screen", 0x9122, make_copy_master)
save_screen_to_backup_a = simple("save_screen_to_backup_a", 0x9140, make_save)
save_screen_to_backup_b = simple("save_screen_to_backup_b", 0x915E, make_save)
clear_sprite_memory = simple("clear_sprite_memory", 0x90FD, make_clear_sprite_memory)
copy_palette = simple("copy_palette", 0x9117, make_palette)
clear_below_sprite = simple("clear_below_sprite", 0x9218, make_clear_below)


def init_player_board(rng):
    p = rng.randrange(2)
    pokes = {0x3A + p: rng.randrange(256), 0x48 + p: rng.randrange(256), 0x3C + p: rng.randrange(256), 0x3E + p: rng.randrange(256)}
    return run_case("init_player_board", "", 0x8E34, regs(rng, p), pokes)


def load_house_waits(rng):
    y = rng.choice([0, 1, 2, 3, 4, 5, 0xFF, rng.randrange(256)])
    pokes = {0xA9 + i: rng.randrange(256) for i in range(3)}
    return run_case("load_house_waits", "", 0x8E44, {"A": rng.randrange(256), "X": rng.randrange(256), "Y": y}, pokes)


def set_level_class(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x38 + p: rng.choice([0, 1, 3, 4, 5, 19, 20, 21, 22, 0xFF, rng.randrange(256)]), 0xE6: rng.randrange(256)}
    return run_case("set_level_class", "", 0x98CD, regs(rng), pokes)


def board_pokes(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x34 + p: rng.choice([0, 1, 2, 3, 4]), 0x38 + p: rng.choice([0, 0, 1, 2, 3, 5, 0xFF, rng.randrange(256)]),
             0xDE: rng.randrange(256), 0x23: rng.choice([0, 1, 2, 4, 6, 8, 10, 12]), 0xA9: rng.randrange(256), 0xAA: rng.randrange(256), 0xAB: rng.randrange(256)}
    for i in range(2):
        pokes[0x3A + i] = rng.randrange(256)
        pokes[0x48 + i] = rng.randrange(256)
        pokes[0x3C + i] = rng.randrange(256)
        pokes[0x3E + i] = rng.randrange(256)
    sparse(rng, pokes, 0x0800, 1024, 40)
    sparse(rng, pokes, 0x0C00, 1024, 20)
    return pokes


def new_game_setup(rng):
    return run_case("new_game_setup", "", 0x8E07, regs(rng), board_pokes(rng))


def board_setup(rng):
    return run_case("board_setup", "", 0x8E18, regs(rng), board_pokes(rng))


def round_setup(rng):
    pokes = board_pokes(rng)
    sparse(rng, pokes, 0x2300, 0x500, 60)
    sparse(rng, pokes, 0x5E, 0xA2, 60)
    for i in range(8):
        pokes[0x08 + i] = rng.randrange(256)
    return run_case("round_setup", "", 0x8DBB, regs(rng), pokes)


def draw_level_marks(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x38 + p: rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 17, 18, 19, 20, 30, 0xFF, rng.randrange(256)]),
             0x46: rng.randrange(256), 0x47: rng.randrange(256), 0x44: rng.randrange(256), 0x45: rng.randrange(256), 0x32: rng.randrange(256), 0x7E: rng.randrange(256)}
    sparse(rng, pokes, 0x0F00, 0x100, 20)
    sparse(rng, pokes, 0x0DE0, 0x1C0, 20)
    return run_case("draw_level_marks", "", 0x8CB1, regs(rng), pokes)


def show_start_sprites(rng):
    pokes = {0x33: rng.randrange(2), 0x89: rng.choice([0, 1, 2, 3]), 0xE3: rng.choice([0, 1]), 0x8D: rng.choice([0, 1])}
    p = pokes[0x33]
    pokes[0x34 + p] = rng.choice([0, 1, 2, 3, 4, 5])
    for i in range(5):
        y, x = rng.randrange(0x24, 0xCD), rng.randrange(256)
        pokes[0x63 + i], pokes[0x68 + i] = y, x
        pokes[0x6D + i] = rng.choice([0, 1, 2, 4, 8, 1, 2, 4, 8])
        if i < 4:
            pokes[0xAC + i] = rng.choice([0, 2, 0x82, 0x42, 0x44, 0x80])
    sparse(rng, pokes, 0x2300, 0x500, 40)
    sparse(rng, pokes, 0x0400, 32, 20)
    return run_case("show_start_sprites", "", 0x8D2C, regs(rng), pokes)


def resume_game(rng):
    pokes = board_pokes(rng)
    pokes.update({0x2B: rng.choice([0, 0, 1, 2, 3, 4]), 0x2D: rng.choice([0, 0, 1, 5]), 0x22: rng.randrange(2), 0x34: rng.choice([0, 1, 2, 3]), 0x35: rng.choice([0, 1, 2, 3]),
                  0x26: rng.randrange(256), 0x2C: rng.randrange(256), 0x28: rng.randrange(256), 0x21: rng.randrange(256)})
    sparse(rng, pokes, 0x1000, 2048, 50)
    sparse(rng, pokes, 0x2300, 0x500, 30)
    for i in range(5):
        y, x = rng.randrange(0x24, 0xCD), rng.randrange(256)
        pokes[0x63 + i], pokes[0x68 + i] = y, x
        pokes[0x6D + i] = rng.choice([1, 2, 4, 8])
    return run_case("resume_game", "", 0x8A33, regs(rng), pokes)


def siren_sound(rng):
    pokes = {0xBC: rng.choice([0x27, 0x28, 0x3F, 0x40, 0x41, 0xF8, rng.randrange(256)]), 0xBD: rng.choice([1, 2, 1, 2, rng.randrange(256)]),
             0xBE: rng.choice([0, 1, 1, 1]), 0x7A: rng.choice([1, 2, 3, 4, 0x80, 0xC0, rng.randrange(256)]), 0xC2: rng.randrange(256)}
    return run_case("siren_sound", "", 0x94B0, regs(rng), pokes)


def draw_pellets(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x3A + p: rng.choice([0x0F, rng.randrange(16), rng.randrange(256)]), 0x32: rng.randrange(256)}
    for k in (0x7B, 0x9C, 0x283, 0x2A4):
        pokes[0x0C00 + k] = rng.choice([0, 1, 2])
    return run_case("draw_pellets", "", 0x9502, regs(rng), pokes)


def update_frightened(rng):
    p = rng.randrange(2)
    pokes = {0x33: p, 0x38 + p: rng.choice([0, 1, 5, 17, 18, 19, 20, rng.randrange(256)]), 0xDA: rng.choice([0, 0, 1, 2, 3, 5, 9, rng.randrange(256)]),
             0xD0: rng.choice([0, 0, 1]), 0xDB: rng.choice([0, 0, 1, 5]), 0xDF: rng.choice([1, 2, 0x3C, rng.randrange(256)]), 0xD9: rng.choice([0, 1, 5, rng.randrange(256)]),
             0xC2: rng.choice([0, 1]), 0x7A: rng.randrange(256), 0xBC: rng.randrange(256), 0xBD: rng.choice([1, 2]), 0xBE: rng.choice([0, 1]),
             0xBF: rng.choice([0x40, 0x90, 0x50]), 0xC0: rng.choice([1, 2]), 0xC1: rng.choice([3, 4, 5])}
    lvl = min(pokes[0x38 + p], 0x12) if pokes[0x38 + p] < 0x13 else 0x12
    pokes[0xDA] = rng.choice([pokes[0xDA], rb(0x9EA4 + lvl), rb(0x9EA4 + lvl) - 1 if rb(0x9EA4 + lvl) else 1])
    for i in range(4):
        pokes[0xAC + i] = rng.choice([0x02, 0x82, 0x80, 0x00, 0x42, 0xC2, 0x84, 0x88, 0x8B, 0xBB, rng.randrange(256)])
        pokes[0x08 + i] = rng.randrange(256)
    return run_case("update_frightened", "", 0x8F5F, regs(rng), pokes)


def death_animation_step(rng):
    pokes = {0xCB: rng.choice([0, 1, 2, 3, 4, 5, 6, 7, rng.randrange(256)]), 0xCC: rng.choice([0, 0, 1, 0x60, rng.randrange(256)]),
             0xCD: rng.choice([0x35, 0x69, 0x6D, 0x25, 0x2D, rng.randrange(256)]), 0xCE: rng.randrange(256), 0xCF: rng.choice([0, 1, 2, 3, 0x80, rng.randrange(256)]),
             0xC8: rng.randrange(256), 0xC9: rng.randrange(256), 0xCA: rng.randrange(256), 0x2C: rng.randrange(256), 0xDE: rng.choice([0, 16, rng.randrange(256)]),
             0x8D: rng.choice([0, 1])}
    return run_case("death_animation_step", "", 0x8E56, regs(rng), pokes)


def draw_death(rng):
    y = rng.randrange(0x24, 0xCD)
    pokes = {0x63 + 4: y, 0xC8: rng.choice([0, 1, 1, 1]), 0xC9: rng.choice([0, 0, 1, 2, 7, 13, 14, 15, rng.randrange(16)]),
             0xCA: rng.choice([0, 1, 2, 7, 0x80, 0xFF, rng.randrange(256)]), 0x46: rng.randrange(256), 0x47: rng.randrange(256)}
    sparse(rng, pokes, 0x2300 + y - 4 if y >= 4 else 0x2300, 0x28, 30)
    return run_case("draw_death", "", 0x8F06, regs(rng), pokes)


def game_state(rng):
    """One pass of GameStep $87D3 in a scenario: title and labels, board clear, jingle, player switch, or play (with a
    ghost on the player, the bonus, the death, the eaten ghost)."""
    pokes = house_pokes(rng, [0, 1, 2, 3])
    p, eat = eating_pokes(rng)
    pokes.update(eat)
    pokes.update(board_pokes(rng))
    pokes[0x33] = p
    for i in range(8):
        pokes[0x11 + i] = pot_value(rng)
    for k, v in {0xEE: rng.choice([0, 1, 2, 4, 8]), 0xEF: rng.randrange(256), 0x88: rng.choice([0, 0, 0, 0, 0x80]), 0x87: rng.choice([0, 0, 0, 1]),
                 0xDB: rng.choice([0, 0, 5]), 0xE3: rng.randrange(256), 0x89: rng.choice([0, 1, 2, 3]), 0x8D: rng.choice([0, 1]), 0x8C: rng.choice([0, 0, 1])}.items():
        pokes[k] = v
    for i in range(7):
        pokes[0x57 + i] = rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 0xFF, 0xFE, 0xF8, rng.randrange(256)])
    y, x = rng.choice([(rb(0x9BC6 + a), rb(0x9BD0 + b)) for a in range(10) for b in range(10)]) if rng.random() < 0.5 else (rng.randrange(0x24, 0xCD), rng.randrange(0x2E, 0xC9))
    pokes[0x63 + 4], pokes[0x68 + 4] = y, x
    pokes[0x6D + 4] = rng.choice([0, 1, 2, 4, 8])
    sparse(rng, pokes, 0x2300, 0x500, 40)
    sparse(rng, pokes, 0x1000, 2048, 20)
    for k in (0x24, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2E, 0x2F, 0x30, 0x31, 0x81, 0xCB, 0xC3, 0xC8, 0x7F, 0x7D):
        pokes[k] = 0
    pokes[0x2D] = rng.choice([0, 0, 1, 0x40])
    pokes[0x22] = rng.randrange(2)
    scenario = rng.random()
    m1, m2, pf = rng.choice([0, 0, 0xFF, rng.randrange(256)]), rng.choice([0, 0, 0xFF, rng.randrange(256)]), rng.choice([0, 0, 2, rng.randrange(256)])
    if scenario < 0.08:
        pokes[0x24] = 2
        pokes[0x2A] = rng.randrange(3)
    elif scenario < 0.14:
        pokes[0x28] = rng.choice([1, 2, 0xFF])
    elif scenario < 0.26:
        pokes[0x2E] = 1
        pokes[0x2F] = rng.choice([0, 1, 2, 3, 3, 4, 5, rng.randrange(256)])
        pokes[0x30] = rng.choice([0, 0, 1, 0x10, rng.randrange(256)])
        pokes[0x31] = rng.choice([0, 1, 2, 3, 7, rng.randrange(256)])
    elif scenario < 0.36:
        pokes[0x2A] = rng.choice([1, 2])
        pokes[0x29] = 0
        pokes[0x81] = rng.choice([0, 1, 0x27, 0x28, 0x29, 0x3F, 0x40, rng.randrange(256)])
        pokes[0xDE] = rng.choice([0, 4, 8, 3, rng.randrange(256)])
    elif scenario < 0.46:
        pokes[0x29] = 1
        pokes[0x2C] = rng.choice([1, 2, 3, 2])
        pokes[0x2B] = rng.choice([0, 0, 1, 2, 3])
        pokes[0x2D] = rng.choice([0, 0, 1])
        pokes[0x2A] = 1
    else:                                       # play
        pokes[0x29] = 1
        pokes[0x2A] = rng.choice([0, 1])
        pokes[0xCB] = rng.choice([0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6])
        pokes[0xC3] = rng.choice([0, 0, 0, 0, 1])
        pokes[0x2E] = rng.choice([0, 0, 0, 0, 1])
        pokes[0x2F] = rng.choice([0, 1])
        pokes[0xC4] = rng.choice([1, 2])
        pokes[0xC5] = rng.choice([0x14, 0x18, 0x84, rng.randrange(256)])
        pokes[0xCC] = rng.choice([0, 1, 0x60])
        if rng.random() < 0.7:                  # a ghost on the player
            i = rng.randrange(4)
            d = rng.choice([0, 1, 3, 4, 5, 6])
            if rng.random() < 0.4:
                pokes[0x63 + 4] = pokes[0x63 + i] = 0x74
                pokes[0x68 + i] = (pokes[0x68 + 4] + rng.choice([-1, 1]) * d) & 0xFF
            else:
                pokes[0x68 + i] = pokes[0x68 + 4]
                pokes[0x63 + i] = (pokes[0x63 + 4] + rng.choice([-1, 1]) * d) & 0xFF
            pokes[0xAC + i] = rng.choice([0x82, 0x82, 0x02, 0x42, 0x80, 0xC2, 0x0A])
            pokes[0xC7] = rng.choice([0, 1, 2, 0xFF])           # the four ghosts of a pellet: 0xFF before the first (the table has four pointers)
            if pokes[0x63 + i] == 0x74 and pokes[0x63 + 4] == 0x74 and rng.random() < 0.7:
                m1 &= ~(1 << i) & 0xFF                      # on the tunnel row the X distance alone decides
                m2 &= ~(1 << i) & 0xFF
            else:
                m1 |= 1 << i
                m2 |= 1 << i
    rnd = rng.randrange(256)
    cmp_text = "%02X,%02X,%02X,%02X" % (m1, m2, pf, rnd)
    hw = {0xC009: m1, 0xC00A: m2, 0xC002: pf, 0xE80A: rnd}
    return pokes, hw, cmp_text


def game_step(rng):
    pokes, hw, cmp_text = game_state(rng)
    return run_case("game_step", cmp_text, 0x87D3, regs(rng), pokes, stop_at={0x7200}, hw_map=hw)


WAIT_RESUME = {0x7228: 0x722C, 0x72A9: 0x72AD, 0x73A6: 0x73AA, 0x73B4: 0x73B8}
WAIT_POINT = {0x7228: 1, 0x72A9: 2, 0x73A6: 3, 0x73B4: 4}


def intermission_chain(rng):
    """One run of IntermissionSetup $7200 as a chain of frames: a vector per wait point (Step 46, ADR-0009). The first has the
    start RAM in its pokes; each next one continues from the RAM the ROM had at the wait (cmp field "chain": no pokes)."""
    level = rng.choice([1, 4, 8, 12, 16, 1, 4, 8, 12, 16, 0, 2, 3, 5, 0xFF])
    p = rng.randrange(2)
    pokes = board_pokes(rng)
    pokes.update({0x33: p, 0x38 + p: level, 0xDE: rng.randrange(256), 0x4A: rng.randrange(256)})
    sparse(rng, pokes, 0x2300, 0x500, 40)
    for i in range(8):
        pokes[0x08 + i] = rng.randrange(256)
    mem = dict(pokes)
    lines = []
    entry, first, point = 0x7200, True, 0
    for _ in range(4000):
        res = S.run(ROM, entry, {"A": rng.randrange(256), "X": point, "Y": rng.randrange(256)}, {}, dict(mem), max_steps=200000, stop_at=set(WAIT_RESUME))
        stopped = res.stopped_at if res.stopped_at is not None else 0
        line = "intermission_frame;%s;00,%02X,00;%s;00,00,00,0,0;%s;%04X" % ("start" if first else "chain", point, fmt(pokes) if first else "", fmt(res.writes), stopped)
        if res.hw_writes:
            line += ";" + " ".join("%04X:%02X" % (a, v) for a, v in res.hw_writes)
        lines.append(line)
        mem.update(res.writes)
        if stopped == 0:
            break
        entry, point, first = WAIT_RESUME[stopped], WAIT_POINT[stopped], False
    return lines


def vertical_blank(rng):
    pokes = {0x20: rng.randrange(256), 0x4A: rng.randrange(256), 0x4B: rng.choice([0, 1, 9, 10, 0x7F, 0x80, 0xFF, rng.randrange(256)])}
    return run_case("vertical_blank", "", 0x85D1, regs(rng), pokes, stop_at={0x85CB})


def key_event(rng):
    key = rng.choice(list(range(16)) * 2 + [rng.randrange(256)])
    pokes = {0x4B: rng.choice([0, 5, 9, 10, 11, 0x7F, 0x80, rng.randrange(256)]), 0x21: rng.choice([0, 1, 2, 3, 4, 5, rng.randrange(256)]), 0x22: rng.randrange(2),
             0x23: rng.choice([0, 1, 2, 3, 4, 5, 11, 12, 13, 0xFF, rng.randrange(256)]), 0x79: rng.choice([0, 0xFF]), 0xF1: rng.randrange(256), 0xF3: rng.randrange(256)}
    if rng.random() < 0.4:                      # the menu keys on a menu screen with a key that counts
        key = rng.choice([0x0A, 0x0B, 0x0B, 0x0B, 0x0C, 0x0D])
        pokes[0x4B] = rng.choice([10, 11, 0x40, 0x80])
        pokes[0x21] = rng.choice([2, 4, 2, 4, 1, 3, 0])
        pokes[0x23] = rng.choice([0, 1, 2, 3, 4, 10, 11, 12, 13])
    return run_case("key_event", "", 0x85E5, {"A": key, "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes, stop_at={0x85CB, 0x8391, 0x8497})


def dli_game(rng):
    pokes = {0x20: rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 8]), 0x7E: rng.randrange(256), 0x53: rng.randrange(256), 0x54: rng.randrange(256), 0x55: rng.randrange(256), 0x56: rng.randrange(256)}
    return run_case("dli_game", "", 0x854F, regs(rng), pokes, stop_at={0x859C})


def dli_title(rng):
    pokes = {0x20: rng.choice([0, 1, 2, 3, 4, 5, 6, 7]), 0x53: rng.randrange(256), 0x54: rng.randrange(256)}
    return run_case("dli_title", "", 0x85A2, regs(rng), pokes, stop_at={0x85CB})


def dli_intermission(rng):
    pokes = {0x4C0: rng.choice([0, 1, 2, 3, 4, 5, rng.randrange(8)])}
    return run_case("dli_intermission", "", 0x751C, regs(rng), pokes, stop_at={0x754A})


def make_main_pass(rng):
    pokes, hw, cmp_text = game_state(rng)
    pokes[0x21] = rng.choice([0, 0, 0, 0, 1, 2, 3, 4, 5])
    pokes[0x79] = rng.choice([0, 0, 0, 0, 0xFF])
    pokes[0x4A] = 0
    pokes[0x26] = rng.choice([0, 0, 1, 5])
    for k in range(0x2000 + 0x39, 0x2000 + 0x3F):
        pokes[k] = rng.choice([0, 0x10 + rng.randrange(10)])
    for k in range(6):
        pokes[0x2000 + 0x2A + k] = rng.choice([0, 0x10 + rng.randrange(10)])
        pokes[0x2000 + 0x47 + k] = rng.choice([0, 0x10 + rng.randrange(10)])
    if rng.random() < 0.3:                      # equal prefixes make the high-score compare walk
        for k in range(rng.randrange(7)):
            pokes[0x2000 + 0x39 + k] = pokes.get(0x2000 + 0x2A + k, 0)
    return run_case("main_pass", cmp_text, 0x850F, {"A": 0, "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes, stop_at={0x850B, 0x7200}, hw_map=hw)   # A = 0: the poll of FrameWait found it clear


def title_pokes(rng):
    p = {0x21: rng.choice([1, 2, 3, 4, 5, 0, rng.randrange(256)]), 0x26: rng.choice([0, 0, 1, 5]), 0x22: rng.randrange(2), 0x23: rng.choice([0, 1, 2, 3, 4, 6, 8, 10, 12, 13, rng.randrange(256)]),
         0xF1: rng.choice([0, 7, 2, 6, rng.randrange(256)]), 0xF3: rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, rng.randrange(256)])}
    sparse(rng, p, 0x1C00, 0x200, 60)
    sparse(rng, p, 0x0F00, 0x100, 30)
    sparse(rng, p, 0x2000, 0x80, 20)
    for i in range(4):
        p[0x0C + i] = rng.randrange(256)
    return p


def title_step(rng):
    pokes = title_pokes(rng)
    return run_case("title_step", "", 0x8719, {"A": pokes[0x21] & 0xFF, "X": rng.randrange(256), "Y": rng.randrange(256)}, pokes)


def title_setup(rng):
    pokes = title_pokes(rng)
    return run_case("title_setup", "", 0x8665, regs(rng), pokes)


def clear_scores_one_player(rng):
    return run_case("clear_scores_one_player", "", 0x8696, regs(rng), title_pokes(rng))


def clear_scores_two_players(rng):
    return run_case("clear_scores_two_players", "", 0x86B2, regs(rng), title_pokes(rng))


def easter_egg(rng):
    p = title_pokes(rng)
    p[0xF3] = rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 9])
    p[0xF1] = rng.choice([0, 7, 2, 6, 2, rng.randrange(256)])
    return run_case("easter_egg", "", 0x9786, regs(rng), p)


def start_game_chain(rng):
    """$8497 as a chain: it waits once for the vertical blank at $84CF when the title state is 0; ends at MainLoop $850B."""
    pokes = board_pokes(rng)
    pokes.update({0x21: rng.choice([0, 0, 0, 1, 2, 3]), 0x22: rng.randrange(2), 0x23: rng.choice([0, 2, 4, 6, 8, 10, 12]), 0x4A: rng.randrange(256)})
    sparse(rng, pokes, 0x0800, 1024, 40)
    sparse(rng, pokes, 0x2000, 0x80, 20)
    mem = dict(pokes)
    lines = []
    entry, first, point = 0x8497, True, 0
    resume = {0x84CF: 0x84D3}
    for _ in range(4):
        res = S.run(ROM, entry, {"A": rng.randrange(256), "X": point, "Y": rng.randrange(256)}, {}, dict(mem), max_steps=200000, stop_at={0x84CF, 0x850B})
        stopped = res.stopped_at if res.stopped_at is not None else 0
        line = "start_game;%s;00,%02X,00;%s;00,00,00,0,0;%s;%04X" % ("start" if first else "chain", point, fmt(pokes) if first else "", fmt(res.writes), stopped)
        if res.hw_writes:
            line += ";" + " ".join("%04X:%02X" % (a, v) for a, v in res.hw_writes)
        lines.append(line)
        mem.update(res.writes)
        if stopped != 0x84CF:
            break
        entry, point, first = resume[stopped], 1, False
    return lines


def boot_case(name, entry):
    def case(rng):
        pokes = {}
        sparse(rng, pokes, 0x20, 0xE0, 80)
        sparse(rng, pokes, 0x2000, 0x100, 60)
        sparse(rng, pokes, 0x1800, 0x400, 30)
        sparse(rng, pokes, 0x3000, 0x400, 30)
        sparse(rng, pokes, 0x0800, 0x400, 30)
        sparse(rng, pokes, 0x0C00, 0x400, 20)
        pokes[0x00] = rng.randrange(256)
        pokes[0x07] = rng.randrange(256)
        for k in (0x0204, 0x0205, 0x020A, 0x020B, 0x05, 0x06):
            pokes[k] = rng.randrange(256)
        return run_case(name, "", entry, regs(rng), pokes, stop_at={0x8497})
    case.__name__ = name
    return case


boot_cold = boot_case("boot_cold", 0x8386)
boot_warm = boot_case("boot_warm", 0x8391)


HEAVY = ['boot_cold', 'boot_warm', 'make_main_pass', 'title_step', 'title_setup', 'start_game_chain', 'game_step', 'copy_master_to_screen', 'save_screen_to_backup_a', 'save_screen_to_backup_b', 'clear_sprite_memory', 'new_game_setup', 'board_setup', 'round_setup', 'resume_game', 'show_start_sprites']
HEAVY_COUNT = 110


def vector_count(name, n):
    if name == 'start_game_chain':
        return 120
    if name == 'make_main_pass':
        return 1000
    if name == 'intermission_chain':
        return 15                        # 15 runs of the whole movie, about 600 frames each
    if name == 'game_step':
        return 1000                      # the largest routine, with the most paths
    return min(n, HEAVY_COUNT) if name in HEAVY else n

CASES = [speed_step, speed_accumulate, step_object, junction_directions, steer_ghost, update_ghost_stage, add_score,
         move_ghost, move_ghost_to_target, update_phase, update_ghost_targets,
         draw_lives, add_score_full, eat_dot, move_player,
         house_exit, house_exit_right, house_exit_left, eyes_return, release_ghosts, update_ghost_states, blink_pellets, update_bonus,
         power_pellet_sound, eyes_sound, eating_sound, silence_sound,
         clear_sprite_edges, draw_player, draw_ghosts, toggle_ghost_flash, clear_bonus_cells, blink_player_label, show_player2_label,
         show_player1_label, update_high_score, wrap_sprites_in_tunnel, extra_life_jingle, bonus_sound, ghost_eaten_sound,
         copy_master_to_screen, save_screen_to_backup_a, save_screen_to_backup_b, clear_sprite_memory, copy_palette, clear_below_sprite, init_player_board,
         load_house_waits, set_level_class, new_game_setup, board_setup, round_setup, draw_level_marks, show_start_sprites,
         resume_game, siren_sound, draw_pellets, update_frightened, death_animation_step, draw_death,
         game_step, intermission_chain,
         vertical_blank, key_event, dli_game, dli_title, dli_intermission, make_main_pass, title_step, title_setup, clear_scores_one_player,
         clear_scores_two_players, easter_egg, start_game_chain,
         boot_cold, boot_warm]


def main(argv):
    n = int(argv[argv.index("--count") + 1]) if "--count" in argv else 600
    seed = int(argv[argv.index("--seed") + 1]) if "--seed" in argv else 39
    lines = []
    counts = {}
    for case in CASES:
        rng = random.Random(seed * 1000 + len(counts))
        for _ in range(vector_count(case.__name__, n)):
            result = case(rng)
            lines.extend(result if isinstance(result, list) else [result])
        counts[case.__name__] = vector_count(case.__name__, n)
    if "--write" in argv:
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, "vectors.txt"), "w", newline="\n") as f:
            f.write("\n".join(lines) + "\n")
        print("written %d vectors to %s" % (len(lines), OUT))
        # every table of the analysis database (analysis/db/tables.csv: start, size, bytes): the test checks that the addresses in
        # include/pm/tables.hpp are starts of these tables and that the accessors read the same bytes
        import csv
        n_tab = 0
        with open(os.path.join(OUT, "tables.txt"), "w", newline="\n") as f:
            for r in csv.DictReader(open(os.path.join(ROOT, "analysis", "db", "tables.csv"))):
                start, size = int(r["start"][1:], 16), int(r["size"])
                f.write("%04X;%d;%s\n" % (start, size, bytes(rb(start + k) for k in range(size)).hex()))
                n_tab += 1
        print("written tables.txt (%d tables)" % n_tab)
    else:
        print({"vectors": len(lines), **counts})
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
