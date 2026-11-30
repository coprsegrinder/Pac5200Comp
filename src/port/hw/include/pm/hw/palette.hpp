#pragma once
// The colours of the picture (Stage 78, Step 51): the RGB value Altirra's GTIA shows for a colour value (hue in the
// high nibble, luminance in the low; luminance bit 0 is not used). Measured, not computed: `tools/gen_palette.py`.
#include <cstdint>

namespace pm::hw {

struct Rgb {
    std::uint8_t r, g, b;
};

Rgb palette_rgb(std::uint8_t colour);

} // namespace pm::hw
