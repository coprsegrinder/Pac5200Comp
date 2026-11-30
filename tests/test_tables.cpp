// The table addresses of include/pm/tables.hpp against the analysis database (analysis/db/tables.csv, dumped by
// oracle_vectors.py): each address must be the start of a known table of at least the stated length, and the accessors
// must read the table's bytes.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "pm/tables.hpp"
#include "pm_test.hpp"

static const char *g_rom_path = nullptr;
static const char *g_tables_path = nullptr;

struct Entry {
    unsigned start;
    unsigned size;
    std::vector<std::uint8_t> bytes;
};

static std::vector<Entry> load_tables(const char *path) {
    std::vector<Entry> out;
    std::FILE *f = std::fopen(path, "r");
    if (f == nullptr) {
        return out;
    }
    char line[8192];
    while (std::fgets(line, sizeof line, f) != nullptr) {
        unsigned start = 0, size = 0;
        char hex[8000];
        if (std::sscanf(line, "%x;%u;%7999s", &start, &size, hex) != 3) {
            continue;
        }
        Entry e = {start, size, {}};
        const std::size_t digits = std::strlen(hex);
        for (std::size_t i = 0; i + 1 < digits; i += 2) {
            const char pair[3] = {hex[i], hex[i + 1], 0};
            e.bytes.push_back(static_cast<std::uint8_t>(std::strtoul(pair, nullptr, 16)));
        }
        out.push_back(e);
    }
    std::fclose(f);
    return out;
}

PM_TEST(table_addresses_are_starts_of_known_tables) {
    if (g_rom_path == nullptr || g_tables_path == nullptr) {
        PM_SKIP("no ROM or table file given");
    }
    const std::vector<Entry> tabs = load_tables(g_tables_path);
    std::FILE *rf = std::fopen(g_rom_path, "rb");
    if (tabs.empty() || rf == nullptr) {
        if (rf != nullptr) {
            std::fclose(rf);
        }
        PM_SKIP("ROM or table file not found (run tools/oracle_vectors.py --write)");
    }
    std::vector<std::uint8_t> rom(pm::kRomSize);
    PM_CHECK(std::fread(rom.data(), 1, rom.size(), rf) == rom.size());
    std::fclose(rf);
    const pm::Tables t = {rom.data()};
    struct Want {
        const char *name;
        std::uint16_t address;
        unsigned length;
    };
    const Want wants[] = {{"speed", pm::table::kSpeed, 9},
                          {"no_reverse", pm::table::kNoReverse, 9},
                          {"stage_low", pm::table::kStageLow, 15},
                          {"stage_high", pm::table::kStageHigh, 15},
                          {"grid_y", pm::table::kGridY, 10},
                          {"grid_x", pm::table::kGridX, 10},
                          {"junction", pm::table::kJunction, 154},
                          {"frequency_a", pm::table::kFrequencyA, 64},
                          {"frequency_b", pm::table::kFrequencyB, 64},
                          {"sound_records", pm::table::kSoundRecords, 236},
                          {"dictionary", pm::table::kDictionary, 63},
                          {"ghost_corners", pm::table::kGhostCorners, 8},
                          {"row_address_low", pm::table::kRowAddrLo, 25},
                          {"row_address_high", pm::table::kRowAddrHi, 25},
                          {"frightened_time", pm::table::kFrightenedTime, 19},
                          {"palette", pm::table::kPalette, 8},
                          {"eat_sweep_falling", pm::table::kEatSweepFalling, 7},
                          {"eat_sweep_rising", pm::table::kEatSweepRising, 7},
                          {"bonus_glyphs", pm::table::kBonusGlyphs, 13},
                          {"jingle_volumes", pm::table::kJingleVolumes, 11},
                          {"mouth_offsets", pm::table::kMouthOffsets, 2},
                          {"player_image_pointers", pm::table::kPlayerImagePointers, 10},
                          {"round_params_column_0", pm::table::kRoundParams, 4},
                          {"round_variables", pm::table::kRoundVariables, 20},
                          {"house_waits", pm::table::kHouseWaits, 3},
                          {"flash_phases", pm::table::kFlashPhases, 19},
                          {"death_image", pm::table::kDeathImage, 16},
                          {"death_pixels", pm::table::kDeathPixels, 14},
                          {"death_rows", pm::table::kDeathRows, 14},
                          {"death_last_image", pm::table::kDeathLastImage, 12},
                          {"intermission_display_list", pm::table::kIntermissionDisplayList, 29},
                          {"intermission_scene_ends", pm::table::kIntermissionSceneEnds, 6},
                          {"intermission_records", pm::table::kIntermissionRecords, 132},
                          {"intermission_second_part", pm::table::kIntermissionSecondPart, 25},
                          {"intermission_images_a", pm::table::kIntermissionImagesA, 20},
                          {"char_base_table", pm::table::kChBaseTable, 5},
                          {"palette_four", pm::table::kPaletteFour, 4},
                          {"dli_colours", pm::table::kDliColours, 4},
                          {"text_change_difficulty", pm::table::kTextChangeDifficulty, 20},
                          {"text_press_start", pm::table::kTextPressStart, 16},
                          {"level_glyphs", pm::table::kLevelGlyphs, 14},
                          {"text_credit_1", pm::table::kTextCredit1, 16},
                          {"text_credit_2", pm::table::kTextCredit2, 16},
                          {"text_players", pm::table::kTextPlayers, 11},
                          {"text_press_1_2", pm::table::kTextPress12, 16},
                          {"text_press_game_level", pm::table::kTextPressGameLevel, 16},
                          {"text_play_game", pm::table::kTextPlayGame, 9},
                          {"secret_keys", pm::table::kSecretKeys, 7},
                          {"text_high_score", pm::table::kTextHighScore, 10},
                          {"reverse_direction", pm::table::kReverseDirection, 9},
                          {"phase_seconds_0", pm::table::kPhaseSeconds, 4},
                          {"phase_seconds_1", pm::table::kPhaseSeconds + 4, 4},
                          {"phase_seconds_2", pm::table::kPhaseSeconds + 8, 4},
                          {"phase_seconds_3", pm::table::kPhaseSeconds + 12, 4},
                          {"phase_seconds_4", pm::table::kPhaseSeconds + 16, 4},
                          {"phase_seconds_5", pm::table::kPhaseSeconds + 20, 4},
                          {"phase_seconds_6", pm::table::kPhaseSeconds + 24, 4}};
    for (const Want &w : wants) {
        const Entry *found = nullptr;
        for (const Entry &e : tabs) {
            if (e.start == w.address) {
                found = &e;
            }
        }
        PM_CHECK(found != nullptr);
        if (found == nullptr) {
            std::printf("  no table starts at $%04X (%s)\n", static_cast<unsigned>(w.address), w.name);
            continue;
        }
        PM_CHECK(found->size >= w.length);
        PM_CHECK(found->bytes.size() == found->size);
        for (unsigned i = 0; i < w.length && i < found->bytes.size(); ++i) {
            PM_CHECK(t.at(pm::table_address(w.address, i)) == found->bytes[i]);
        }
    }
    // the typed accessors
    PM_CHECK(pm::speed_step_value(t, 0) == 0);
    PM_CHECK(pm::speed_step_value(t, 1) == 0x11);
    PM_CHECK(pm::speed_step_value(t, 8) == 0x81);
    PM_CHECK(pm::grid_y(t, 0) == 0x2C);
    PM_CHECK(pm::grid_y(t, 9) == 0xC4);
    PM_CHECK(pm::grid_x(t, 0) == 0x3A);
    PM_CHECK(pm::grid_x(t, 9) == 0xBE);
    PM_CHECK(pm::phase_second(t, 3, 2) == t.at(0x98BD + 2));
    PM_CHECK(pm::reverse_direction(t, 1) == 2 && pm::reverse_direction(t, 2) == 1);
    PM_CHECK(pm::reverse_direction(t, 4) == 8 && pm::reverse_direction(t, 8) == 4);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_tables_path = argv[2];
    }
    return pmt::run_all();
}
