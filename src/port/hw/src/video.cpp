#include "pm/hw/video.hpp"

namespace pm::hw {

namespace {

// GTIA register indexes (address - `$C000`)
constexpr unsigned kSizep0 = 0x08;
constexpr unsigned kSizem = 0x0C;
constexpr unsigned kGrafp0 = 0x0D;
constexpr unsigned kGrafm = 0x11;
constexpr unsigned kColpm0 = 0x12;
constexpr unsigned kColpf0 = 0x16;
constexpr unsigned kColbk = 0x1A;
constexpr unsigned kPrior = 0x1B;
constexpr unsigned kGractl = 0x1D;
// ANTIC register indexes (address - `$D400`)
constexpr unsigned kDmactl = 0x00;
constexpr unsigned kChactl = 0x01;
constexpr unsigned kDlistl = 0x02;
constexpr unsigned kPmbase = 0x07;
constexpr unsigned kHscrol = 0x04;
constexpr unsigned kChbase = 0x09;

constexpr unsigned kPlayfieldLeft = 2 * 0x30; // half clock of the normal-width playfield's first pixel
constexpr unsigned kPlayfieldRight = 2 * 0xD0;

// Object classes for the priority order: players 0-3, playfield 0-3, background.
enum Object : unsigned { P0, P1, P2, P3, PF0, PF1, PF2, PF3, BK, kObjects };

// The order in which the objects hide one another for each of GTIA's four priority settings (first = in front).
const Object kOrder[4][kObjects] = {
    {P0, P1, P2, P3, PF0, PF1, PF2, PF3, BK},
    {P0, P1, PF0, PF1, PF2, PF3, P2, P3, BK},
    {PF0, PF1, PF2, PF3, P0, P1, P2, P3, BK},
    {PF0, PF1, P0, P1, P2, P3, PF2, PF3, BK},
};

unsigned size_factor(unsigned bits) { return (bits & 3) == 3 ? 4 : ((bits & 3) == 1 ? 2 : 1); }

std::uint32_t due_time(const TimedWrite &w) {
    return (static_cast<std::uint32_t>(w.line) * 114u + w.cycle) * 4u + kWriteLatency;
}

std::uint16_t row_byte_address(const LineInfo &info, unsigned index) {
    return static_cast<std::uint16_t>((info.row_address & 0xF000u) | ((info.row_address + index) & 0xFFFu));
}

} // namespace

void Video::write(std::uint16_t address, std::uint8_t value) {
    if (address >= 0xC000 && address < 0xC020) {
        gtia_[address - 0xC000u] = value;
    } else if (address >= 0xD400 && address < 0xD410) {
        antic_[address - 0xD400u] = value;
    }
}

std::uint8_t compose_pixel(std::uint8_t priority_register, unsigned sprite_bits, unsigned pf_class,
                           std::uint8_t background, const std::uint8_t sprite_colour[5]) {
    bool present[kObjects] = {};
    std::uint8_t colour[kObjects] = {};
    const Object pf = pf_class >= 4 ? BK : static_cast<Object>(PF0 + pf_class);
    present[pf] = true;
    colour[pf] = background;
    for (unsigned k = 0; k < 4; ++k) {
        if (((sprite_bits >> k) & 1u) != 0) {
            present[P0 + k] = true;
            colour[P0 + k] = sprite_colour[k];
        }
    }
    if ((sprite_bits & 0x10u) != 0) { // the missiles of the fifth player are one object with playfield 3's colour
        present[pf] = false;          // in place of what the playfield has there
        present[PF3] = true;
        colour[PF3] = sprite_colour[4];
    }
    unsigned priority = 0;
    for (unsigned b = 0; b < 4; ++b) {
        if (((priority_register >> b) & 1) != 0) {
            priority = b;
            break;
        }
    }
    std::uint8_t result = background;
    for (const Object o : kOrder[priority]) {
        if (present[o]) {
            result = colour[o];
            break;
        }
    }
    return static_cast<std::uint8_t>(result & 0xFE);
}

void Video::render(const Memory &memory, const TimedWrite *events, std::size_t count, Frame &frame, Layers *layers) {
    std::size_t next = 0;
    const auto apply_until = [&](std::uint32_t time) {
        while (next < count && due_time(events[next]) <= time) {
            write(events[next].address, events[next].value);
            ++next;
        }
    };
    apply_until(kFirstDisplayLine * kHalfClocksPerLine + kPictureLeft);
    static LineInfo lines[kEndDisplayLine];
    for (LineInfo &l : lines) {
        l = LineInfo();
    }
    walk_display_list(memory, static_cast<std::uint16_t>(antic_[kDlistl] | antic_[kDlistl + 1] << 8), lines,
                      antic_[kDmactl] & 3u);

    for (unsigned line = kFirstDisplayLine; line < kEndDisplayLine; ++line) {
        const LineInfo &info = lines[line];
        for (unsigned x = 0; x < kFrameWidth; ++x) {
            const unsigned half = kPictureLeft + x; // the half colour clock within the line
            apply_until(line * kHalfClocksPerLine + half);
            const bool single = (antic_[kDmactl] & 0x10) != 0;
            const unsigned clock = half / 2;

            // the playfield pixel: its class and colour
            Object pf = BK;
            std::uint8_t pf_colour = gtia_[kColbk];
            if ((antic_[kDmactl] & 3) == 2 && info.mode != 0 && half >= kPlayfieldLeft && half < kPlayfieldRight) {
                // half clocks from the left edge of the data: with fine scrolling the data starts a wide playfield's 16
                // clocks to the left, delayed by HSCROL clocks
                const unsigned dx = half - kPlayfieldLeft + (info.hscroll ? 32u - 2u * (antic_[kHscrol] & 15u) : 0u);
                const std::uint8_t chbase = antic_[kChbase];
                if (info.mode == 2) {
                    const std::uint8_t code = memory.at(row_byte_address(info, dx / 8));
                    unsigned glyph_line = info.glyph_line;
                    if ((antic_[kChactl] & 4) != 0) {
                        glyph_line = 7 - glyph_line;
                    }
                    const std::uint8_t row = memory.at(
                        static_cast<std::uint16_t>(((chbase & 0xFCu) << 8) + (code & 0x7Fu) * 8u + glyph_line));
                    unsigned on = (row >> (7 - dx % 8)) & 1u;
                    if ((code & 0x80) != 0) {
                        on = (antic_[kChactl] & 1) != 0 ? 0 : (((antic_[kChactl] & 2) != 0) ? on ^ 1u : on);
                    }
                    pf = PF2;
                    pf_colour = static_cast<std::uint8_t>(
                        on != 0 ? ((gtia_[kColpf0 + 2] & 0xF0) | (gtia_[kColpf0 + 1] & 0x0F)) : gtia_[kColpf0 + 2]);
                } else if (info.mode == 4) {
                    const unsigned pixel = dx / 2;
                    const std::uint8_t code = memory.at(row_byte_address(info, pixel / 4));
                    const std::uint8_t row = memory.at(
                        static_cast<std::uint16_t>(((chbase & 0xFCu) << 8) + (code & 0x7Fu) * 8u + info.glyph_line));
                    const unsigned value = (row >> (6 - 2 * (pixel % 4))) & 3u;
                    if (value != 0) {
                        const unsigned which = value == 3 && (code & 0x80) != 0 ? 3 : value - 1;
                        pf = static_cast<Object>(PF0 + which);
                        pf_colour = gtia_[kColpf0 + which];
                    }
                } else if (info.mode == 6 || info.mode == 7) {
                    const unsigned pixel = dx / 2;
                    const std::uint8_t code = memory.at(row_byte_address(info, pixel / 8));
                    const unsigned glyph_line = info.mode == 7 ? info.glyph_line / 2u : info.glyph_line;
                    const std::uint8_t row = memory.at(
                        static_cast<std::uint16_t>(((chbase & 0xFEu) << 8) + (code & 0x3Fu) * 8u + glyph_line));
                    if (((row >> (7 - pixel % 8)) & 1u) != 0) {
                        const unsigned which = code >> 6;
                        pf = static_cast<Object>(PF0 + which);
                        pf_colour = gtia_[kColpf0 + which];
                    }
                }
            }

            // players and missiles
            bool present[kObjects] = {};
            std::uint8_t colour[kObjects] = {};
            bool fifth = false;
            present[pf] = true;
            colour[pf] = pf_colour;
            const std::uint8_t pmbase = antic_[kPmbase];
            const std::uint16_t base = static_cast<std::uint16_t>((single ? pmbase & 0xFCu : pmbase & 0xF8u) << 8);
            const unsigned index = single ? line : line / 2;
            const bool player_data = (antic_[kDmactl] & 8) != 0 && (gtia_[kGractl] & 2) != 0;
            const bool missile_data = (antic_[kDmactl] & 4) != 0 && (gtia_[kGractl] & 1) != 0;
            const std::uint8_t missiles =
                missile_data ? memory.at(static_cast<std::uint16_t>(base + (single ? 0x300u : 0x180u) + index))
                             : gtia_[kGrafm];
            for (unsigned k = 0; k < 4; ++k) {
                const std::uint8_t graphics =
                    player_data ? memory.at(static_cast<std::uint16_t>(
                                      base + (single ? 0x400u + 0x100u * k : 0x200u + 0x80u * k) + index))
                                : gtia_[kGrafp0 + k];
                const unsigned factor = size_factor(gtia_[kSizep0 + k]);
                const unsigned start = gtia_[k]; // HPOSPk
                if (clock >= start && clock < start + 8 * factor &&
                    ((graphics >> (7 - (clock - start) / factor)) & 1u) != 0) {
                    present[P0 + k] = true;
                    colour[P0 + k] = gtia_[kColpm0 + k];
                }
                const unsigned msize = size_factor(static_cast<unsigned>(gtia_[kSizem]) >> (2 * k));
                const unsigned mstart = gtia_[4 + k]; // HPOSMk
                if (clock >= mstart && clock < mstart + 2 * msize) {
                    const unsigned bit =
                        (clock - mstart) / msize == 0 ? 1u : 0u; // the left pixel is the high bit of the pair
                    if (((missiles >> (2 * k + bit)) & 1u) != 0) {
                        if ((gtia_[kPrior] & 0x10) != 0) { // fifth player: one object with playfield 3's colour
                            fifth = true;
                            present[pf] =
                                false; // the missile pixel is playfield 3's in place of what the playfield has there
                            present[PF3] = true;
                            colour[PF3] = gtia_[kColpf0 + 3];
                        } else {
                            present[P0 + k] = true;
                            colour[P0 + k] = gtia_[kColpm0 + k];
                        }
                    }
                }
            }
            unsigned priority = 0;
            for (unsigned b = 0; b < 4; ++b) {
                if (((gtia_[kPrior] >> b) & 1) != 0) {
                    priority = b;
                    break;
                }
            }
            std::uint8_t result = gtia_[kColbk];
            for (const Object o : kOrder[priority]) {
                if (present[o]) {
                    result = colour[o];
                    break;
                }
            }
            frame.colour[line - kFirstDisplayLine][x] = static_cast<std::uint8_t>(result & 0xFE);
            if (layers != nullptr) {
                const unsigned row = line - kFirstDisplayLine;
                layers->background[row][x] = static_cast<std::uint8_t>(pf_colour & 0xFE);
                layers->pf_class[row][x] = static_cast<std::uint8_t>(pf == BK ? 4u : pf - PF0);
                unsigned bits = 0;
                for (unsigned k = 0; k < 4; ++k) {
                    const bool on = present[P0 + k];
                    bits |= on ? 1u << k : 0u;
                    layers->sprite_colour[k][row][x] = on ? static_cast<std::uint8_t>(colour[P0 + k] & 0xFE) : 0;
                }
                layers->sprite_colour[4][row][x] = fifth ? static_cast<std::uint8_t>(gtia_[kColpf0 + 3] & 0xFE) : 0;
                layers->sprites[row][x] = static_cast<std::uint8_t>(bits | (fifth ? 0x10u : 0u));
                layers->priority[row] = gtia_[kPrior];
            }
        }
    }
    apply_until(0xFFFFFFFFu);
}

} // namespace pm::hw
