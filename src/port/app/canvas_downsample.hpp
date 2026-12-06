#pragma once
// The finer picture of the unlocked frame rate (`interpolator.hpp`: `factor` times the machine's picture each way, a
// sprite standing between two of the machine's pixels) brought back to the machine's own size by the mean of each
// `factor` x `factor` block of it (docs/shader-chain.md, Step 74). A CRT shader needs the game's own lines and pixels
// (its scanlines are the game's lines, its filters count in the game's pixels), and a sprite that is part of the way
// between two pixels then shows as the mixture of its colour and the background's: the motion stays smooth. Where
// nothing moves the canvas is the machine's picture enlarged, and the mean is the picture itself, colour for colour.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pm::app {

// `canvas` is `width` x `height` (both multiples of `factor`), colours as 0x00RRGGBB; `out` becomes
// `width / factor` x `height / factor`.
inline void downsample_canvas(const std::uint32_t *canvas, int width, int height, int factor,
                              std::vector<std::uint32_t> &out) {
    const int w = width / factor, h = height / factor;
    const unsigned n = static_cast<unsigned>(factor * factor);
    out.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned sum[3] = {0, 0, 0};
            for (int dy = 0; dy < factor; ++dy) {
                const std::uint32_t *row = canvas +
                                           static_cast<std::size_t>(y * factor + dy) * static_cast<std::size_t>(width) +
                                           static_cast<std::size_t>(x * factor);
                for (int dx = 0; dx < factor; ++dx) {
                    sum[0] += row[dx] >> 16 & 0xFFu;
                    sum[1] += row[dx] >> 8 & 0xFFu;
                    sum[2] += row[dx] & 0xFFu;
                }
            }
            out[static_cast<std::size_t>(y * w + x)] =
                ((sum[0] + n / 2) / n) << 16 | ((sum[1] + n / 2) / n) << 8 | ((sum[2] + n / 2) / n);
        }
    }
}

} // namespace pm::app
