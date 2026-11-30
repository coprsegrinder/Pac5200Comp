#include "pm/hw/gtia.hpp"

#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"

namespace pm::hw {

namespace {

constexpr unsigned kFirstLine = 8;        // the first display scan line
constexpr unsigned kEndLine = 248;        // one past the last
constexpr unsigned kPlayfieldLeft = 0x30; // the first colour clock of the normal-width playfield
constexpr unsigned kClocks = 272;
constexpr std::uint16_t kShadowDlist = 0x0005; // SDLSTL, SDLSTH
constexpr std::uint16_t kShadowDmactl = 0x0007;

std::uint8_t byte_at(const Ram &ram, const Tables &t, std::uint16_t address) {
    return address < 0x4000 ? ram_at(ram, address) : t.at(address);
}

// One scan line of the playfield as far as collisions go: the row of a mode-4 text line and the line within its glyphs.
struct Line {
    bool mode4 = false;
    std::uint16_t row_address = 0;
    std::uint8_t glyph_line = 0;
};

unsigned mode_height(unsigned mode) {
    static const unsigned heights[16] = {1, 1, 8, 10, 8, 16, 8, 16, 8, 4, 4, 2, 1, 2, 1, 1};
    return heights[mode & 15];
}

unsigned mode_row_bytes(unsigned mode) {
    switch (mode) {
    case 6:
    case 7:
    case 0x0B:
    case 0x0C:
        return 20;
    case 8:
    case 9:
    case 0x0A:
        return 10;
    default:
        return 40;
    }
}

// Walks the display list ANTIC runs (up to the jump that ends the frame) and says, for every display scan line, what
// the playfield shows there.
void walk_display_list(const Ram &ram, const Tables &t, Line (&lines)[kEndLine]) {
    std::uint16_t list = static_cast<std::uint16_t>(ram_at(ram, kShadowDlist) | ram_at(ram, kShadowDlist + 1) << 8);
    unsigned scan = kFirstLine;
    std::uint16_t memory = 0;
    for (unsigned step = 0; step < 512 && scan < kEndLine; ++step) {
        const std::uint8_t instruction = byte_at(ram, t, list);
        list = static_cast<std::uint16_t>(list + 1);
        const unsigned mode = instruction & 0x0F;
        if (mode == 0) { // blank lines
            scan += ((instruction >> 4) & 7) + 1;
            continue;
        }
        if (mode == 1) { // jump, or jump and wait for the vertical blank
            const std::uint16_t target = static_cast<std::uint16_t>(
                byte_at(ram, t, list) | byte_at(ram, t, static_cast<std::uint16_t>(list + 1)) << 8);
            if ((instruction & 0x40) != 0) {
                return;
            }
            list = target;
            continue;
        }
        if ((instruction & 0x40) != 0) { // load memory scan counter
            memory = static_cast<std::uint16_t>(byte_at(ram, t, list) |
                                                byte_at(ram, t, static_cast<std::uint16_t>(list + 1)) << 8);
            list = static_cast<std::uint16_t>(list + 2);
        }
        const unsigned height = mode_height(mode);
        for (unsigned line = 0; line < height && scan + line < kEndLine; ++line) {
            lines[scan + line].mode4 = mode == 4;
            lines[scan + line].row_address = memory;
            lines[scan + line].glyph_line = static_cast<std::uint8_t>(line);
        }
        memory = static_cast<std::uint16_t>(memory + mode_row_bytes(mode));
        scan += height;
    }
}

} // namespace

void Gtia::write(std::uint16_t address, std::uint8_t value) {
    if (address >= kHposp0 && address < kHposp0 + 4) {
        hposp_[address - kHposp0] = value;
    } else if (address >= kHposm0 && address < kHposm0 + 4) {
        hposm_[address - kHposm0] = value;
    } else if (address == kHitclr) {
        m1pl_ = m2pl_ = m2pf_ = 0;
    } else if (address == kPmbase) {
        pmbase_ = value;
    }
}

void Gtia::apply(const Output &out) {
    for (unsigned i = 0; i < out.count; ++i) {
        write(out.writes[i].address, out.writes[i].value);
    }
}

void Gtia::display(const Ram &ram, const Tables &t, std::uint8_t chbase) {
    if ((ram_at(ram, kShadowDmactl) & 0x0C) != 0x0C) { // missile and player DMA both enabled
        return;
    }
    static Line lines[kEndLine];
    for (Line &l : lines) {
        l = Line();
    }
    walk_display_list(ram, t, lines);
    const std::uint16_t base = static_cast<std::uint16_t>(pmbase_ << 8);
    for (unsigned s = kFirstLine; s < kEndLine; ++s) {
        const std::uint8_t missiles = ram_at(ram, static_cast<std::uint16_t>(base + 0x300 + s));
        bool missile_pixel[4][kClocks] = {};
        for (unsigned n = 1; n <= 2; ++n) { // only missiles 1 and 2 are read
            const unsigned bits = (missiles >> (2 * n)) & 3;
            if ((bits & 2) != 0) {
                missile_pixel[n][hposm_[n]] = true;
            }
            if ((bits & 1) != 0) {
                missile_pixel[n][hposm_[n] + 1] = true;
            }
        }
        for (unsigned k = 0; k < 4; ++k) {
            const std::uint8_t graphics = ram_at(ram, static_cast<std::uint16_t>(base + 0x400 + 0x100 * k + s));
            for (unsigned b = 0; b < 8; ++b) {
                if ((graphics & (0x80 >> b)) != 0) {
                    const unsigned clock = hposp_[k] + b;
                    if (missile_pixel[1][clock]) {
                        m1pl_ = static_cast<std::uint8_t>(m1pl_ | 1u << k);
                    }
                    if (missile_pixel[2][clock]) {
                        m2pl_ = static_cast<std::uint8_t>(m2pl_ | 1u << k);
                    }
                }
            }
        }
        if (lines[s].mode4) {
            for (unsigned clock = kPlayfieldLeft; clock < kPlayfieldLeft + 160; ++clock) {
                if (!missile_pixel[2][clock]) {
                    continue;
                }
                const unsigned x = clock - kPlayfieldLeft;
                const std::uint8_t code = byte_at(ram, t, static_cast<std::uint16_t>(lines[s].row_address + x / 4));
                const std::uint8_t row =
                    byte_at(ram, t, static_cast<std::uint16_t>(chbase * 256 + (code & 0x7F) * 8 + lines[s].glyph_line));
                const unsigned colour = (row >> (6 - 2 * (x % 4))) & 3;
                if (colour == 1) {
                    m2pf_ = static_cast<std::uint8_t>(m2pf_ | 1);
                } else if (colour == 2) {
                    m2pf_ = static_cast<std::uint8_t>(m2pf_ | 2);
                } else if (colour == 3) {
                    m2pf_ = static_cast<std::uint8_t>(m2pf_ | ((code & 0x80) != 0 ? 8 : 4));
                }
            }
        }
    }
}

} // namespace pm::hw
