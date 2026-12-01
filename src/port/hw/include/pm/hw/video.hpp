#pragma once
// The picture the 5200's ANTIC and GTIA make from the core's RAM image and the hardware registers (Stage 78, Step 51):
// for every scan line 8-247 and every half colour clock of the part of the line Altirra shows (the "normal" overscan:
// 168 colour clocks = 336 half clocks), the colour value (hue and luminance as the colour registers hold them,
// luminance bit 0 clear). The platform layer maps the values to RGB (`palette.hpp`) and shows the frame.
//
// What is modelled, as far as the game uses it (checked pixel for pixel against Altirra, `tests/test_video.cpp`):
//  - ANTIC: the display list (`antic.hpp`) with the modes 2 (hires text), 4 (four-colour text), 6 and 7 (one-colour
//  text of
//    20 columns, 8 and 16 lines), the normal-width playfield, the character base (CHBASE) and the player/missile base
//    (PMBASE) as of each scan line, the display list pointer as of the first display line;
//  - GTIA: the colour registers as of each half colour clock (register writes carry the scan line and CPU cycle of the
//    write), players and missiles with their sizes, positions, colours and DMA data, the priority register with one
//    priority bit (the game uses 1: players above the playfield; and the fifth-player bit: the missiles take the colour
//    of playfield 3),
// plus the horizontal fine scrolling of the intermission (HSCROL, the wider fetch).
// Not modelled (the game does not use it): vertical scrolling, the narrow and wide playfields, GTIA's other modes,
// multicolour players, the other ANTIC modes.
#include <cstddef>
#include <cstdint>

#include "pm/hw/antic.hpp"

namespace pm::hw {

constexpr unsigned kFrameWidth = 336;  // half colour clocks shown per line
constexpr unsigned kFrameHeight = 240; // scan lines 8-247
constexpr unsigned kPictureLeft = 88;  // the half colour clock of the picture's first column (colour clock `$2C`)
constexpr unsigned kHalfClocksPerLine = 456;
constexpr unsigned kWriteLatency = 4; // half clocks from the start of a write's cycle to its effect

struct Frame {
    std::uint8_t colour[kFrameHeight][kFrameWidth];
};

// A register write of the frame with the scan line and CPU cycle (0-113) of the line it happens on.
struct TimedWrite {
    std::uint16_t line;
    std::uint16_t cycle;
    std::uint16_t address;
    std::uint8_t value;
};

// The picture in its parts, for the smoothing of motion (`interpolator.hpp`): the playfield alone, and where each of
// the four players (with its missile) is, with its colour. `Video::render` fills it when given one.
struct Layers {
    std::uint8_t background[kFrameHeight][kFrameWidth]; // the colour of the playfield and background alone
    std::uint8_t pf_class[kFrameHeight][kFrameWidth];   // 0-3: playfield colour 0-3; 4: the background
    std::uint8_t sprites[kFrameHeight]
                        [kFrameWidth]; // bit k: player k or its missile covers the pixel (hidden or not); bit 4:
                                       // the missiles of the fifth player (PRIOR bit 4: playfield colour 3)
    std::uint8_t sprite_colour[5][kFrameHeight][kFrameWidth]; // the colour of player k (of the fifth player: colour 3)
                                                              // where it covers the pixel
    std::uint8_t priority[kFrameHeight];                      // GTIA's priority register of the line (bits 0-3 used)
};

// The colour a pixel has: the objects present hide one another in the order GTIA's priority register says.
std::uint8_t compose_pixel(std::uint8_t priority_register, unsigned sprite_bits, unsigned pf_class,
                           std::uint8_t background, const std::uint8_t sprite_colour[5]);

class Video {
  public:
    // A write to a GTIA (`$C000-$C01F`) or ANTIC (`$D400-$D40F`) register; other addresses are ignored.
    void write(std::uint16_t address, std::uint8_t value);

    // Draws the frame whose registers are the current ones and whose changes are `events` (in time order); the
    // registers stay as the last event left them.
    void render(const Memory &memory, const TimedWrite *events, std::size_t count, Frame &frame,
                Layers *layers = nullptr);

    // The registers as they stand (for tests): GTIA `$C000 + index`, ANTIC `$D400 + index`.
    std::uint8_t gtia_register(unsigned index) const { return gtia_[index & 31]; }
    std::uint8_t antic_register(unsigned index) const { return antic_[index & 15]; }

  private:
    std::uint8_t gtia_[32] = {};
    std::uint8_t antic_[16] = {};
};

} // namespace pm::hw
