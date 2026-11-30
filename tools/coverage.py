#!/usr/bin/env python3
"""Stage 77 coverage: every one of the 107 functions of the analysis database against the C++ port (Step 48).

For each function entry of analysis/db/functions.csv the table in this file says how the port covers it:

  translated  a C++ function of src/port/core that is checked against the ROM by an oracle test (the vector name is the case of
              tools/oracle_vectors.py that runs the entry, or that runs a routine that contains it)
  part        an entry point or tail inside a translated routine (a label of the ROM that the C++ function includes)
  replaced    done by a C++ function of another shape (the stream decoders and their primitives, the sprite-page fill)
  firmware    belongs to the console's firmware contract, which the frame driver of Stage 80 provides

`--check` verifies that the table has exactly the functions of the database, that every named C++ function exists in the
sources, that every named vector case exists in tools/oracle_vectors.py and that every entry the generators run is in the
table; `--write` writes docs/function-coverage.md. Nothing derived from the ROM is written (only addresses and names).

Usage: python -I tools/coverage.py [--check] [--write]
"""
import csv
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# entry: (kind, C++ function or note, vector case or the covering entry)
T = "translated"
P = "part"
R = "replaced"
FW = "firmware"
TABLE = {
    0x7000: (T, "player::move_player", "move_player"),
    0x7200: (T, "intermission::intermission_step", "intermission_frame"),
    0x73E3: (T, "sound::sound_sequencer_step", "intermission_frame"),
    0x7411: (T, "intermission (scroll_step)", "intermission_frame"),
    0x741D: (T, "intermission (scroll)", "intermission_frame"),
    0x744A: (P, "rts of $7411", 0x7411),
    0x744B: (T, "intermission (animate)", "intermission_frame"),
    0x746A: (P, "store in $744B", 0x744B),
    0x746D: (P, "dispatch of $744B to $7470 or $74AD", 0x744B),
    0x7470: (T, "intermission (draw_rows)", "intermission_frame"),
    0x74AC: (P, "rts of $7470", 0x7470),
    0x74F7: (T, "intermission (move_players)", "intermission_frame"),
    0x751C: (T, "interrupts::dli_intermission", "dli_intermission"),
    0x8386: (T, "boot::boot (cold)", "boot_cold"),
    0x8391: (T, "boot::boot", "boot_warm"),
    0x8497: (T, "main_loop::start_game", "start_game"),
    0x854F: (T, "interrupts::dli_game", "dli_game"),
    0x85A2: (T, "interrupts::dli_title", "dli_title"),
    0x85CB: (FW, "the interrupt exit of the firmware (pull Y, X, A, RTI)", None),
    0x85D1: (T, "interrupts::vertical_blank", "vertical_blank"),
    0x85E5: (T, "interrupts::key_event", "key_event"),
    0x8650: (T, "common::set_display_list_blank", "intermission_frame"),
    0x8665: (T, "frontend::title_setup", "title_setup"),
    0x8696: (T, "frontend::clear_scores_one_player", "clear_scores_one_player"),
    0x86A6: (P, "tail of $8696 and $86B2", 0x8696),
    0x86B2: (T, "frontend::clear_scores_two_players", "clear_scores_two_players"),
    0x86CC: (R, "common::decode_b", "boot_cold"),
    0x8700: (R, "decoder primitive of common::decode_a/decode_b", 0x86CC),
    0x8702: (R, "decoder primitive", 0x86CC),
    0x8708: (R, "decoder primitive (rts)", 0x86CC),
    0x8709: (R, "decoder primitive", 0x86CC),
    0x8712: (R, "decoder primitive", 0x86CC),
    0x8719: (T, "frontend::title_step", "title_step"),
    0x87D3: (T, "main_loop::game_step", "game_step"),
    0x8A33: (T, "session::resume_game", "resume_game"),
    0x8B23: (T, "session::update_high_score", "update_high_score"),
    0x8B45: (T, "session::wrap_sprites_in_tunnel", "wrap_sprites_in_tunnel"),
    0x8B54: (P, "clip_sprite of $8B45", 0x8B45),
    0x8BB9: (T, "sound::extra_life_jingle", "extra_life_jingle"),
    0x8BEC: (T, "sound::bonus_sound", "bonus_sound"),
    0x8C28: (T, "ghosts::toggle_ghost_flash", "toggle_ghost_flash"),
    0x8CB1: (T, "session::draw_level_marks", "draw_level_marks"),
    0x8D2C: (T, "session::show_start_sprites", "show_start_sprites"),
    0x8D36: (T, "common::draw_lives", "draw_lives"),
    0x8D63: (P, "tail of $8D36", 0x8D36),
    0x8D66: (P, "tail of $8D36", 0x8D36),
    0x8D6A: (T, "session::clear_bonus_cells", "clear_bonus_cells"),
    0x8D75: (T, "session::blink_player_label", "blink_player_label"),
    0x8D93: (T, "session::show_player2_label", "show_player2_label"),
    0x8D99: (P, "put_label of $8D93", 0x8D93),
    0x8DAB: (T, "session::show_player1_label", "show_player1_label"),
    0x8DB1: (P, "put_label of $8DAB", 0x8DAB),
    0x8DBA: (P, "rts of $8D75", 0x8D75),
    0x8DBB: (T, "session::round_setup", "round_setup"),
    0x8E07: (T, "session::new_game_setup", "new_game_setup"),
    0x8E18: (T, "session::board_setup", "board_setup"),
    0x8E34: (T, "session::init_player_board", "init_player_board"),
    0x8E44: (T, "session::load_house_waits", "load_house_waits"),
    0x8E56: (T, "death::death_animation_step", "death_animation_step"),
    0x8F5E: (P, "rts of $8F06 (draw_death)", 0x87D3),
    0x8F5F: (T, "ghosts::update_frightened", "update_frightened"),
    0x8FEA: (T, "sound::power_pellet_sound", "power_pellet_sound"),
    0x903B: (P, "AUDC2 store of $8FEA and $903F", 0x903F),
    0x903F: (T, "sound::eyes_sound", "eyes_sound"),
    0x905C: (T, "sound::ghost_eaten_sound", "ghost_eaten_sound"),
    0x90C8: (T, "sound::eating_sound", "eating_sound"),
    0x90EE: (P, "AUDC1 store of $90C8", 0x90C8),
    0x90F1: (P, "rts of $90C8", 0x90C8),
    0x90F2: (T, "sound::silence_sound", "silence_sound"),
    0x90FD: (T, "common::clear_sprite_memory", "clear_sprite_memory"),
    0x9104: (R, "the page fill of common::clear_sprite_memory", 0x90FD),
    0x9117: (T, "common::copy_palette", "copy_palette"),
    0x9122: (T, "common::copy_master_to_screen", "copy_master_to_screen"),
    0x9140: (T, "common::save_screen_to_backup_a", "save_screen_to_backup_a"),
    0x915E: (T, "common::save_screen_to_backup_b", "save_screen_to_backup_b"),
    0x917C: (T, "player::draw_player", "draw_player"),
    0x920F: (T, "common::clear_sprite_edges", "clear_sprite_edges"),
    0x9218: (T, "common::clear_below_sprite", "clear_below_sprite"),
    0x9224: (T, "player::eat_dot", "eat_dot"),
    0x935C: (T, "common::add_score", "add_score"),
    0x93CF: (T, "common::junction_directions", "junction_directions"),
    0x94F7: (T, "ghosts::blink_pellets", "blink_pellets"),
    0x9502: (T, "ghosts::draw_pellets", "draw_pellets"),
    0x9534: (P, "tail of $94F7", 0x94F7),
    0x9538: (T, "ghosts::update_bonus", "update_bonus"),
    0x95A8: (T, "ghosts::update_ghost_states", "update_ghost_states"),
    0x9633: (T, "ghosts::house_exit", "house_exit"),
    0x964E: (P, "house_move of $9633", 0x9633),
    0x9667: (T, "ghosts::house_exit_right", "house_exit_right"),
    0x966D: (P, "tail of $9667", 0x9667),
    0x9671: (T, "ghosts::house_exit_left", "house_exit_left"),
    0x9677: (P, "tail of $9671", 0x9671),
    0x967B: (T, "ghosts::eyes_return", "eyes_return"),
    0x96AB: (T, "ghosts::release_ghosts", "release_ghosts"),
    0x96DC: (P, "bounce_in_house of $96AB", 0x96AB),
    0x96FC: (T, "ghosts::draw_ghosts", "draw_ghosts"),
    0x9786: (T, "frontend::easter_egg", "easter_egg"),
    0x97B4: (T, "common::steer_ghost", "steer_ghost"),
    0x985B: (T, "ghosts::update_phase", "update_phase"),
    0x98CD: (T, "session::set_level_class", "set_level_class"),
    0x98E3: (T, "common::step_object", "step_object"),
    0x9921: (T, "common::update_ghost_stage", "update_ghost_stage"),
    0x9972: (T, "ghosts::move_ghost", "move_ghost"),
    0x99B1: (T, "ghosts::move_ghost_to_target", "move_ghost_to_target"),
    0x99D6: (T, "common::speed_step", "speed_step"),
    0x99E2: (T, "common::speed_accumulate", "speed_accumulate"),
    0x9A06: (T, "ghosts::update_ghost_targets", "update_ghost_targets"),
}


def functions():
    rows = list(csv.DictReader(open(os.path.join(ROOT, "analysis", "db", "functions.csv"), encoding="utf-8")))
    return [(int(r["entry"][1:], 16), int(r["bytes"]), r["kind"]) for r in rows]


def ranges():
    """entry -> list of (first, last) address ranges of the function (a function may have several)."""
    out = {}
    for r in csv.DictReader(open(os.path.join(ROOT, "analysis", "db", "functions.csv"), encoding="utf-8")):
        out[int(r["entry"][1:], 16)] = [(int(a[1:], 16), int(b[1:], 16)) for a, b in (x.split("-") for x in r["ranges"].split())]
    return out


def sources():
    text = ""
    for f in glob.glob(os.path.join(ROOT, "src", "port", "core", "**", "*.cpp"), recursive=True):
        text += open(f, encoding="utf-8", errors="replace").read()
    return text


def cases():
    text = open(os.path.join(ROOT, "tools", "oracle_vectors.py"), encoding="utf-8").read()
    names = set(re.findall(r'run_case\("([a-z_0-9]+)"', text)) | set(re.findall(r'"(intermission_frame|start_game)', text))
    names |= set(re.findall(r'case\("([a-z_0-9]+)", 0x', text)) | set(re.findall(r'simple\("([a-z_0-9]+)"', text))
    names |= set(re.findall(r'show_player_label\(0x[0-9A-F]+, "([a-z_0-9]+)"', text)) | set(re.findall(r'house_case\("([a-z_0-9]+)"', text))
    names |= set(re.findall(r'boot_case\("([a-z_0-9]+)"', text))
    return names


def entries_run():
    text = open(os.path.join(ROOT, "tools", "oracle_vectors.py"), encoding="utf-8").read()
    found = set(int(a, 16) for a in re.findall(r'run_case\("[a-z_0-9]+", [^,]+, 0x([0-9A-Fa-f]{4})', text))
    found |= set(int(a, 16) for a in re.findall(r'(?:simple|show_player_label|house_case|boot_case)\(\s*(?:"[a-z_0-9]+",\s*)?0x([0-9A-Fa-f]{4})', text))
    found |= set(int(a, 16) for a in re.findall(r'(?:simple|house_case|boot_case)\("[a-z_0-9]+", 0x([0-9A-Fa-f]{4})', text))
    return found


def check():
    fn = functions()
    problems = []
    entries = {e for e, _, _ in fn}
    for e in sorted(entries - set(TABLE)):
        problems.append("function $%04X is not in the table" % e)
    for e in sorted(set(TABLE) - entries):
        problems.append("table entry $%04X is not a function of the database" % e)
    src = sources()
    vec = cases()
    for e, (kind, what, ref) in sorted(TABLE.items()):
        if kind == T:
            name = re.sub(r"^.*::", "", what).split(" ")[0].split("(")[0]
            if "(" in what:
                name = re.search(r"\((\w+)\)", what).group(1)
            if name not in src:
                problems.append("$%04X: C++ function %s not found in src/port/core" % (e, name))
            if ref not in vec:
                problems.append("$%04X: vector case %s not found in tools/oracle_vectors.py" % (e, ref))
        elif kind in (P, R) and isinstance(ref, str):
            if ref not in vec:
                problems.append("$%04X: vector case %s not found" % (e, ref))
        elif kind in (P, R) and ref not in entries:
            problems.append("$%04X: covering entry $%04X is not a function" % (e, ref))
        elif kind in (P, R) and TABLE.get(ref, (None,))[0] not in (T, R):
            problems.append("$%04X: covering entry $%04X is not translated" % (e, ref))
    # every entry a generator runs must be in the table or inside a translated function (the generators also start routines
    # at labels, for example $8D2C or the resume points)
    for e in sorted(entries_run()):
        if e not in TABLE and e not in (0x7228,):
            inside = [a for a, rs in ranges().items() if any(lo <= e <= hi for lo, hi in rs)]
            if not inside:
                problems.append("generator runs $%04X which is in no function" % e)
    return problems


def write():
    fn = functions()
    count = {T: 0, P: 0, R: 0, FW: 0}
    lines = ["# Coverage of the 107 functions by the C++ port (Stage 77)", "",
             "Generated by `python -I tools/coverage.py --write` from `analysis/db/functions.csv` and the table in that file; "
             "checked by `--check`. Only addresses and names.", "",
             "| Entry | Bytes | Kind | C++ | Checked by |", "|---|---|---|---|---|"]
    for e, size, kind in sorted(fn):
        k, what, ref = TABLE[e]
        count[k] += 1
        by = ("vector case `%s`" % ref) if isinstance(ref, str) else (("covered by $%04X" % ref) if ref else "frame driver (Stage 80)")
        lines.append("| `$%04X` | %d | %s | %s | %s |" % (e, size, k, what.replace("|", "/"), by))
    lines += ["", "**Total:** %d functions: %d translated, %d parts of translated routines (entry points and tails), %d replaced by another shape, "
              "%d belong to the firmware contract." % (len(fn), count[T], count[P], count[R], count[FW]), ""]
    open(os.path.join(ROOT, "docs", "function-coverage.md"), "w", encoding="utf-8", newline="\n").write("\n".join(lines))
    return count


def main(argv):
    if "--write" in argv:
        c = write()
        print("written docs/function-coverage.md:", c)
    problems = check()
    for p in problems:
        print("PROBLEM", p)
    if "--check" in argv or problems:
        print("RESULT:", "PASS (%d functions accounted for)" % len(functions()) if not problems else "FAIL (%d)" % len(problems))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
