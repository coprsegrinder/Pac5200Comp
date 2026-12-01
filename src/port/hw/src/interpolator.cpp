#include "pm/hw/interpolator.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "pm/hw/palette.hpp"

namespace pm::hw {

namespace {

// How far a sprite may have moved between two frames and still be the same sprite, and how much its size may change (a
// mouth opening).
constexpr double kMaxMoveX = 8.0; // half colour clocks
constexpr double kMaxMoveY = 6.0; // scan lines
constexpr unsigned kMaxSizeChange = 8;

std::uint32_t rgb_of(std::uint8_t colour) {
    const Rgb c = palette_rgb(colour);
    return static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | c.b;
}

} // namespace

void Interpolator::find_sprites(const Layers &layers, std::vector<Sprite> &out) {
    out.clear();
    static std::vector<std::uint8_t> seen;
    std::vector<std::uint16_t> stack;
    for (unsigned player = 0; player < 5; ++player) {
        seen.assign(static_cast<std::size_t>(kFrameWidth) * kFrameHeight, 0);
        for (unsigned y0 = 0; y0 < kFrameHeight; ++y0) {
            for (unsigned x0 = 0; x0 < kFrameWidth; ++x0) {
                const std::size_t start = static_cast<std::size_t>(y0) * kFrameWidth + x0;
                if (seen[start] != 0 || ((layers.sprites[y0][x0] >> player) & 1u) == 0) {
                    continue;
                }
                Sprite s;
                s.player = player;
                s.left = s.right = x0;
                s.top = s.bottom = y0;
                stack.assign(1, static_cast<std::uint16_t>(start));
                seen[start] = 1;
                while (!stack.empty()) {
                    const std::uint16_t cell = stack.back();
                    stack.pop_back();
                    const unsigned x = cell % kFrameWidth, y = cell / kFrameWidth;
                    s.cells.push_back(cell);
                    s.left = std::min(s.left, x);
                    s.right = std::max(s.right, x);
                    s.top = std::min(s.top, y);
                    s.bottom = std::max(s.bottom, y);
                    // eight neighbours, and across a gap of one pixel to the left and right (a player of double width
                    // is drawn with them all, but a missile and its player's pixels can have a one-pixel gap)
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -2; dx <= 2; ++dx) {
                            const int nx = static_cast<int>(x) + dx, ny = static_cast<int>(y) + dy;
                            if (nx < 0 || ny < 0 || nx >= static_cast<int>(kFrameWidth) ||
                                ny >= static_cast<int>(kFrameHeight)) {
                                continue;
                            }
                            const std::size_t n =
                                static_cast<std::size_t>(ny) * kFrameWidth + static_cast<unsigned>(nx);
                            if (seen[n] == 0 && ((layers.sprites[ny][nx] >> player) & 1u) != 0) {
                                seen[n] = 1;
                                stack.push_back(static_cast<std::uint16_t>(n));
                            }
                        }
                    }
                }
                out.push_back(std::move(s));
            }
        }
    }
}

void Interpolator::push(const Layers &layers) {
    previous_sprites_ = std::move(current_sprites_);
    current_ = layers;
    find_sprites(current_, current_sprites_);
    // pair every sprite with the nearest alike sprite of the same player in the previous frame, nearest pairs first
    struct Pair {
        double distance;
        std::size_t now, before;
    };
    std::vector<Pair> pairs;
    for (std::size_t i = 0; i < current_sprites_.size(); ++i) {
        const Sprite &c = current_sprites_[i];
        const double cx = (c.left + c.right) / 2.0, cy = (c.top + c.bottom) / 2.0;
        for (std::size_t j = 0; j < previous_sprites_.size(); ++j) {
            const Sprite &p = previous_sprites_[j];
            if (p.player != c.player) {
                continue;
            }
            const double dx = cx - (p.left + p.right) / 2.0, dy = cy - (p.top + p.bottom) / 2.0;
            const auto change = [](unsigned a, unsigned b) { return a > b ? a - b : b - a; };
            if (std::fabs(dx) > kMaxMoveX || std::fabs(dy) > kMaxMoveY ||
                change(c.right - c.left, p.right - p.left) > kMaxSizeChange ||
                change(c.bottom - c.top, p.bottom - p.top) > kMaxSizeChange) {
                continue;
            }
            pairs.push_back({dx * dx + dy * dy, i, j});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair &a, const Pair &b) { return a.distance < b.distance; });
    std::vector<std::uint8_t> used(previous_sprites_.size(), 0);
    paired_ = unpaired_ = 0;
    for (const Pair &p : pairs) {
        Sprite &c = current_sprites_[p.now];
        if (c.paired || used[p.before] != 0) {
            continue;
        }
        const Sprite &b = previous_sprites_[p.before];
        c.paired = true;
        used[p.before] = 1;
        c.move_x = (c.left + c.right) / 2.0 - (b.left + b.right) / 2.0;
        c.move_y = (c.top + c.bottom) / 2.0 - (b.top + b.bottom) / 2.0;
    }
    for (const Sprite &s : current_sprites_) {
        (s.paired ? paired_ : unpaired_) += 1;
    }
    // the playfield layer on the canvas
    base_.resize(static_cast<std::size_t>(kCanvasWidth) * kCanvasHeight);
    for (unsigned y = 0; y < kFrameHeight; ++y) {
        for (unsigned x = 0; x < kFrameWidth; ++x) {
            const std::uint32_t rgb = rgb_of(current_.background[y][x]);
            for (unsigned j = 0; j < kScale; ++j) {
                std::uint32_t *row = &base_[static_cast<std::size_t>(y * kScale + j) * kCanvasWidth + x * kScale];
                for (unsigned i = 0; i < kScale; ++i) {
                    row[i] = rgb;
                }
            }
        }
    }
    ++frames_;
}

void Interpolator::compose(double t, std::uint32_t *out) const {
    std::memcpy(out, base_.data(), base_.size() * sizeof(std::uint32_t));
    t = std::min(1.0, std::max(0.0, t));
    struct Entry {
        std::uint32_t index; // cy * kCanvasWidth + cx
        std::uint8_t player;
        std::uint8_t colour;
    };
    static std::vector<Entry> entries;
    entries.clear();
    for (const Sprite &s : current_sprites_) {
        // a paired sprite is drawn back along its move by the part of the way still to go
        const int ox = s.paired ? static_cast<int>(std::lround(-(1.0 - t) * s.move_x * kScale)) : 0;
        const int oy = s.paired ? static_cast<int>(std::lround(-(1.0 - t) * s.move_y * kScale)) : 0;
        for (const std::uint16_t cell : s.cells) {
            const unsigned x = cell % kFrameWidth, y = cell / kFrameWidth;
            const std::uint8_t colour = current_.sprite_colour[s.player][y][x];
            for (unsigned j = 0; j < kScale; ++j) {
                const int cy = static_cast<int>(y * kScale + j) + oy;
                if (cy < 0 || cy >= static_cast<int>(kCanvasHeight)) {
                    continue;
                }
                for (unsigned i = 0; i < kScale; ++i) {
                    const int cx = static_cast<int>(x * kScale + i) + ox;
                    if (cx >= 0 && cx < static_cast<int>(kCanvasWidth)) {
                        entries.push_back(
                            {static_cast<std::uint32_t>(cy) * kCanvasWidth + static_cast<std::uint32_t>(cx),
                             static_cast<std::uint8_t>(s.player), colour});
                    }
                }
            }
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.index < b.index; });
    for (std::size_t i = 0; i < entries.size();) {
        std::size_t end = i;
        unsigned bits = 0;
        std::uint8_t colours[5] = {};
        while (end < entries.size() && entries[end].index == entries[i].index) {
            bits |= 1u << entries[end].player;
            colours[entries[end].player] = entries[end].colour;
            ++end;
        }
        const unsigned cx = entries[i].index % kCanvasWidth / kScale, cy = entries[i].index / kCanvasWidth / kScale;
        out[entries[i].index] = rgb_of(compose_pixel(current_.priority[cy], bits, current_.pf_class[cy][cx],
                                                     current_.background[cy][cx], colours));
        i = end;
    }
}

} // namespace pm::hw
