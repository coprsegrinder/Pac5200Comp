#pragma once
// Constants and small types of the game's data (Stage 75). Names are inferred (ADR-0005); each value has its evidence
// in the findings.
#include <cstdint>

namespace pm {

// The five sprite objects: four ghosts and the player (F-183).
constexpr unsigned kGhostCount = 4;
constexpr unsigned kPlayerObject = 4;
constexpr unsigned kObjectCount = 5;
constexpr unsigned kPlayerCount = 2;

// Direction bits of `actor_dir` and the requested direction (F-197, F-267).
namespace dir {
constexpr std::uint8_t kNone = 0x00;
constexpr std::uint8_t kUp = 0x01;
constexpr std::uint8_t kDown = 0x02;
constexpr std::uint8_t kLeft = 0x04;
constexpr std::uint8_t kRight = 0x08;
} // namespace dir

// `ghost_mode`: bit 7 is set while the ghost is frightened (F-274, F-278); `$02` is the ordinary in-maze mode.
namespace ghost_mode {
constexpr std::uint8_t kNormal = 0x02;
constexpr std::uint8_t kFrightenedBit = 0x80;
} // namespace ghost_mode

// Translated keypad keys the game acts on (F-268, F-287).
namespace key {
constexpr std::uint8_t kNone = 0xFF;
constexpr std::uint8_t kOnePlayerTwoPlayer = 0x0A; // `*`
constexpr std::uint8_t kGameLevel = 0x0B;          // `#`
constexpr std::uint8_t kStart = 0x0C;
constexpr std::uint8_t kPause = 0x0D;
constexpr std::uint8_t kReset = 0x0E;
} // namespace key

// Maze playfield: 23 rows of 40 glyph codes (F-294); the pixel position of a tile (F-294).
constexpr unsigned kMazeRows = 23;
constexpr unsigned kMazeColumns = 40;
constexpr unsigned kMazeTop = 0x24;  // Y = kMazeTop + 8 x row
constexpr unsigned kMazeLeft = 0x2E; // X = kMazeLeft + 4 x column
constexpr std::uint8_t kGlyphEmpty = 0;
constexpr std::uint8_t kGlyphDot = 1;
constexpr std::uint8_t kGlyphPellet = 2;
constexpr std::uint8_t kGlyphLife = 155; // glyph 27 with bit 7 (F-294)

// The score line: six screen-code digits per player; `$00` blank, `$10-$19` the digits.
constexpr unsigned kScoreDigits = 6;
constexpr std::uint16_t kScoreLineOffset[2] = {0x2A, 0x47}; // first digit of player 1 and 2 in `score_line`

} // namespace pm
