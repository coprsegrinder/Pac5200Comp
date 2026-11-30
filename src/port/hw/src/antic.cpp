#include "pm/hw/antic.hpp"

#include "pm/ram_access.hpp"

namespace pm::hw {

std::uint8_t Memory::at(std::uint16_t address) const {
    if (address < 0x4000) {
        return ram_at(*ram, address);
    }
    if (address >= 0xF800 && firmware != nullptr) {
        return firmware[address - 0xF800];
    }
    if (address >= 0x4000 && address < 0xC000) {
        // the 16 KB cartridge as Altirra maps it (Step 51): the first 8 KB at `$4000`, the second at `$8000`, each
        // repeated in its 16 KB
        const std::uint16_t offset = address & 0x1FFFu;
        return tables->at(static_cast<std::uint16_t>(kProgramBase + (address >= 0x8000 ? 0x2000u : 0u) + offset));
    }
    return 0;
}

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

void walk_display_list(const Memory &memory, std::uint16_t list, LineInfo (&lines)[kEndDisplayLine], unsigned width) {
    unsigned scan = kFirstDisplayLine;
    std::uint16_t screen = 0;
    for (unsigned step = 0; step < 512 && scan < kEndDisplayLine; ++step) {
        const std::uint8_t instruction = memory.at(list);
        list = static_cast<std::uint16_t>(list + 1);
        const unsigned mode = instruction & 0x0F;
        if (mode == 0) { // blank lines
            scan += ((instruction >> 4) & 7) + 1;
            if ((instruction & 0x80) != 0 && scan <= kEndDisplayLine) {
                lines[scan - 1].dli = true;
            }
            continue;
        }
        if (mode == 1) { // jump, or jump and wait for the vertical blank
            const std::uint16_t target =
                static_cast<std::uint16_t>(memory.at(list) | memory.at(static_cast<std::uint16_t>(list + 1)) << 8);
            if ((instruction & 0x40) != 0) {
                return;
            }
            list = target;
            continue;
        }
        if ((instruction & 0x40) != 0) { // load memory scan counter
            screen = static_cast<std::uint16_t>(memory.at(list) | memory.at(static_cast<std::uint16_t>(list + 1)) << 8);
            list = static_cast<std::uint16_t>(list + 2);
        }
        const unsigned height = mode_height(mode);
        for (unsigned line = 0; line < height && scan + line < kEndDisplayLine; ++line) {
            lines[scan + line].mode = static_cast<std::uint8_t>(mode);
            lines[scan + line].row_address = screen;
            lines[scan + line].glyph_line = static_cast<std::uint8_t>(line);
            lines[scan + line].hscroll = (instruction & 0x10) != 0;
        }
        unsigned fetch = width;
        if ((instruction & 0x10) != 0 && fetch < 3) {
            ++fetch; // fine scrolling fetches the next wider playfield
        }
        if ((instruction & 0x80) != 0 && scan + height <= kEndDisplayLine) {
            lines[scan + height - 1].dli = true;
        }
        screen =
            static_cast<std::uint16_t>(screen + mode_row_bytes(mode) * (fetch == 3 ? 6u : (fetch == 1 ? 4u : 5u)) / 5u);
        scan += height;
    }
}

} // namespace pm::hw
