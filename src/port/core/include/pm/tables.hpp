#pragma once
// The ROM-held tables the game reads (ADR-0006 decision 6): the core reads them from the user's ROM; the repository
// holds only their addresses. Program addresses follow ADR-0004: file offset + `$6000`.
#include <cstdint>

#include "pm/rom.hpp"

namespace pm {

constexpr std::uint16_t kProgramBase = 0x6000;

struct Tables {
    const std::uint8_t *rom; // 16,384 bytes, validated by rom_is_valid

    // One byte at a program address (`$6000-$9FFF`; the address is wrapped into the image).
    std::uint8_t at(std::uint16_t program_address) const {
        return rom[static_cast<std::uint16_t>(program_address - kProgramBase) & 0x3FFFu];
    }
};

namespace table {
constexpr std::uint16_t kSpeed = 0x99FD; // 9 values 0, $11, ... $81: the accumulator's step by speed magnitude (F-273)
constexpr std::uint16_t kNoReverse = 0x9852;  // 9 masks by direction: the open directions without turning back (F-274)
constexpr std::uint16_t kStageLow = 0x9954;   // 15 thresholds by level (dots eaten): below it ghost stage 2 (F-276)
constexpr std::uint16_t kStageHigh = 0x9963;  // 15 thresholds by level: below it stage 3, else stage 4 (F-276)
constexpr std::uint16_t kGridY = 0x9BC6;      // 10 vertical coordinates of the junction grid (F-199)
constexpr std::uint16_t kGridX = 0x9BD0;      // 10 horizontal coordinates of the junction grid
constexpr std::uint16_t kJunction = 0x9416;   // 10 rows of 16 direction masks (10 used), bit 7 = restricted for ghosts
constexpr std::uint16_t kFrequencyA = 0x9C83; // 64 values for AUDF1 (start jingle, F-300)
constexpr std::uint16_t kFrequencyB = 0x9CC3; // 64 values for AUDF2
constexpr std::uint16_t kSoundRecords = 0x7EE0; // 59 records of 4 bytes (intermission music, F-299)
constexpr std::uint16_t kDictionary = 0x9D75;   // 63 entries of the stream decoder B (F-084)
constexpr std::uint16_t kStreamMaze = 0x81E1;   // decoder A: the maze master, 920 bytes (F-295)
constexpr std::uint16_t kStreamFontB = 0x8003;  // decoder B: font B, 808 bytes
constexpr std::uint16_t kStreamFontA = 0x9DF9;  // decoder B: font A glyphs 1-20, 160 bytes
constexpr std::uint16_t kRawFontA = 0x9E5B;     // 32 raw bytes copied to RAM `$18A8`
constexpr std::uint16_t kPhaseSeconds =
    0x98B1; // 7 groups of 4 (by level class): the seconds at which scatter or chase starts (F-275)
constexpr std::uint16_t kReverseDirection = 0x9E9B; // 9 values by direction bit: the opposite direction (F-275)
// 4 (x, y) pairs: the corner each ghost heads for when not chasing (F-197)
constexpr std::uint16_t kGhostCorners = 0x9D19;
// 256 bytes from `Start` (`$8386`, code), read as a table of "random" Y targets (F-197)
constexpr std::uint16_t kRandomTargetY = 0x8386;
// 25 low and 25 high bytes: the screen address of maze row n, `$0C00` + 40 x n (F-176)
constexpr std::uint16_t kRowAddrLo = 0x9290;
constexpr std::uint16_t kRowAddrHi = 0x92A9;
// 19 values by level: the length of the frightened time in seconds (copied to `frightened_time`)
constexpr std::uint16_t kFrightenedTime = 0x9C27;
// 8 bytes: the start colours of the five objects and the playfield (copied to the colour shadows `pcolr0..`)
constexpr std::uint16_t kPalette = 0x9C11;
// 7 + 7 frequencies: the falling and the rising sweep of the eating sound
constexpr std::uint16_t kEatSweepFalling = 0x9D0B;
constexpr std::uint16_t kEatSweepRising = 0x9D12;
// 13 glyph codes by level: the bonus symbol (its two glyph codes are this value and the next)
constexpr std::uint16_t kBonusGlyphs = 0x9D21;
// 11 values: the volumes (AUDC4) of the extra-life jingle
constexpr std::uint16_t kJingleVolumes = 0x8BE1;
// 2+ values: the player's mouth animation offsets; and 5 pointers to the four mouth images plus the closed one
constexpr std::uint16_t kMouthOffsets = 0x9B98;
constexpr std::uint16_t kPlayerImagePointers = 0x9BA8;
// the ghost images: 10 bytes each at offsets 0 (up), `$0A` (down), `$14` (left), `$1E` (right), `$28` (frightened),
// `$32` (eyes)
constexpr std::uint16_t kGhostImages = 0x9AF0;
// 28 bytes: the round parameters, 7 columns of 4 (one per level class), copied to `round_params`
constexpr std::uint16_t kRoundParams = 0x9AD4;
// 20 bytes copied to `$5E-$71` at every round start
constexpr std::uint16_t kRoundVariables = 0x9BB2;
// 3 + 3 values: the waits of ghosts 1-3 in the house by level (copied to `$A9-$AB`)
constexpr std::uint16_t kHouseWaits = 0x9C21;
// 19 values by level: the number of flashing phases of the frightened ghosts
constexpr std::uint16_t kFlashPhases = 0x9EA4;
// the death animation: a 16-row image, 14 pixel bytes with the rows they go to, and the last image
constexpr std::uint16_t kDeathImage = 0x9B88;
constexpr std::uint16_t kDeathPixels = 0x9B9A;
constexpr std::uint16_t kDeathRows = 0x9EB7;
constexpr std::uint16_t kDeathLastImage = 0x9C3A;
// The intermission: the 29-byte display list, six end offsets, six 22-byte scene records, 25 bytes of the second part
// of scene 2, and two tables of 10 pointers to the images
constexpr std::uint16_t kIntermissionDisplayList = 0x754E;
constexpr std::uint16_t kIntermissionSceneEnds = 0x756B;
constexpr std::uint16_t kIntermissionRecords = 0x7571;
constexpr std::uint16_t kIntermissionSecondPart = 0x75F5;
constexpr std::uint16_t kIntermissionImagesA = 0x760E;
constexpr std::uint16_t kIntermissionImagesB = 0x761A;
// The title screen and the interrupt handlers (Step 47)
constexpr std::uint16_t kChBaseTable = 0x9DBE;          // 5 character-set bases of the title display-list interrupts
constexpr std::uint16_t kPlayfieldColours = 0x7922;     // 4 columns of 6 (COLPF0-3 by intermission scene)
constexpr std::uint16_t kPaletteFour = 0x9C19;          // 4 colours copied to the colour shadows `$0C-$0F`
constexpr std::uint16_t kDliColours = 0x9C1D;           // 4 values copied to `$53-$56`
constexpr std::uint16_t kTextChangeDifficulty = 0x9DC3; // 20 screen codes
constexpr std::uint16_t kTextPressStart = 0x9DD7;       // 16
constexpr std::uint16_t kLevelGlyphs = 0x9DEB;          // 14: the game-level glyph by `game_level`
constexpr std::uint16_t kTextCredit1 = 0x9E7B;          // 16
constexpr std::uint16_t kTextCredit2 = 0x9E8B;          // 16
constexpr std::uint16_t kTextPlayers = 0x9F24;          // 11
constexpr std::uint16_t kTextPress12 = 0x9F2F;          // 16
constexpr std::uint16_t kTextPressGameLevel = 0x9F3F;   // 16
constexpr std::uint16_t kTextPlayGame = 0x9F4F;         // 9
constexpr std::uint16_t kSecretKeys = 0x97AD;           // 7: the key sequence of the credit screen
constexpr std::uint16_t kTextHighScore = 0x9DB4;        // 10 screen codes of the high-score label
} // namespace table

inline std::uint16_t table_address(std::uint16_t base, unsigned index) {
    return static_cast<std::uint16_t>(base + index);
}

inline std::uint8_t speed_step_value(const Tables &t, unsigned index) {
    return t.at(table_address(table::kSpeed, index));
}
inline std::uint8_t no_reverse_mask(const Tables &t, unsigned dir) {
    return t.at(table_address(table::kNoReverse, dir));
}
inline std::uint8_t stage_low(const Tables &t, unsigned level) { return t.at(table_address(table::kStageLow, level)); }
inline std::uint8_t stage_high(const Tables &t, unsigned level) {
    return t.at(table_address(table::kStageHigh, level));
}
inline std::uint8_t grid_y(const Tables &t, unsigned i) { return t.at(table_address(table::kGridY, i)); }
inline std::uint8_t grid_x(const Tables &t, unsigned i) { return t.at(table_address(table::kGridX, i)); }
inline std::uint8_t phase_second(const Tables &t, unsigned group, unsigned level_class) {
    return t.at(table_address(table::kPhaseSeconds, group * 4 + level_class));
}
inline std::uint8_t reverse_direction(const Tables &t, unsigned dir) {
    return t.at(table_address(table::kReverseDirection, dir));
}
inline std::uint8_t ghost_corner(const Tables &t, unsigned index) {
    return t.at(table_address(table::kGhostCorners, index));
}
inline std::uint8_t random_target_y(const Tables &t, unsigned index) {
    return t.at(table_address(table::kRandomTargetY, index));
}
inline std::uint8_t row_address_low(const Tables &t, unsigned row) {
    return t.at(table_address(table::kRowAddrLo, row));
}
inline std::uint8_t row_address_high(const Tables &t, unsigned row) {
    return t.at(table_address(table::kRowAddrHi, row));
}
inline std::uint8_t frightened_seconds(const Tables &t, unsigned level) {
    return t.at(table_address(table::kFrightenedTime, level));
}
inline std::uint8_t palette_colour(const Tables &t, unsigned i) { return t.at(table_address(table::kPalette, i)); }
inline std::uint8_t eat_sweep(const Tables &t, bool rising, unsigned i) {
    return t.at(table_address(rising ? table::kEatSweepRising : table::kEatSweepFalling, i));
}
inline std::uint8_t bonus_glyph(const Tables &t, unsigned level) {
    return t.at(table_address(table::kBonusGlyphs, level));
}
inline std::uint8_t jingle_volume(const Tables &t, unsigned i) { return t.at(table_address(table::kJingleVolumes, i)); }
inline std::uint8_t mouth_offset(const Tables &t, unsigned i) { return t.at(table_address(table::kMouthOffsets, i)); }
// A little-endian 16-bit program address at a table position (the ROM's pointer tables).
inline std::uint16_t table_word(const Tables &t, std::uint16_t address) {
    return static_cast<std::uint16_t>(t.at(address) | t.at(static_cast<std::uint16_t>(address + 1)) << 8);
}
inline std::uint8_t round_param(const Tables &t, unsigned column, unsigned level_class) {
    return t.at(table_address(table::kRoundParams, column * 4 + level_class));
}
inline std::uint8_t house_wait(const Tables &t, unsigned index) {
    return t.at(table_address(table::kHouseWaits, index));
}
inline std::uint8_t junction_mask(const Tables &t, unsigned index) {
    return t.at(table_address(table::kJunction, index));
}

} // namespace pm
