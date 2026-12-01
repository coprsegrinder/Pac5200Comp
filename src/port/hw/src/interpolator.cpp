#include "pm/hw/interpolator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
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
    std::vector<std::uint32_t> stack;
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
                stack.assign(1, static_cast<std::uint32_t>(start));
                seen[start] = 1;
                while (!stack.empty()) {
                    const std::uint32_t cell = stack.back();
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
                                stack.push_back(static_cast<std::uint32_t>(n));
                            }
                        }
                    }
                }
                out.push_back(std::move(s));
            }
        }
    }
}

void Interpolator::push(const Layers &layers, bool follow) {
    previous_sprites_ = std::move(current_sprites_);
    previous_ = current_;
    current_ = layers;
    find_sprites(current_, current_sprites_);
    // Pair every sprite with a sprite of the same player in the previous frame, and find how far it moved: the shift
    // that lays the two best over each other (not the shift of the centres of their boxes: a mouth that opens changes
    // the box). A pair must share half of the smaller one.
    struct Pair {
        unsigned overlap;
        int shift_x, shift_y;
        std::size_t now, before;
    };
    std::vector<Pair> pairs;
    const auto bit_before = [&](int x, int y, unsigned player) {
        if (x < 0 || y < 0 || x >= static_cast<int>(kFrameWidth) || y >= static_cast<int>(kFrameHeight)) {
            return false;
        }
        return ((previous_.sprites[y][x] >> player) & 1u) != 0;
    };
    for (std::size_t i = 0; i < (follow ? current_sprites_.size() : 0); ++i) {
        const Sprite &c = current_sprites_[i];
        const double cx = (c.left + c.right) / 2.0, cy = (c.top + c.bottom) / 2.0;
        for (std::size_t j = 0; j < previous_sprites_.size(); ++j) {
            const Sprite &p = previous_sprites_[j];
            if (p.player != c.player) {
                continue;
            }
            const double dx = cx - (p.left + p.right) / 2.0, dy = cy - (p.top + p.bottom) / 2.0;
            const auto change = [](unsigned a, unsigned b) { return a > b ? a - b : b - a; };
            if (std::fabs(dx) > kMaxMoveX + 2 || std::fabs(dy) > kMaxMoveY + 2 ||
                change(c.right - c.left, p.right - p.left) > kMaxSizeChange ||
                change(c.bottom - c.top, p.bottom - p.top) > kMaxSizeChange) {
                continue;
            }
            Pair best{0, 0, 0, i, j};
            for (int sy = -static_cast<int>(kMaxMoveY); sy <= static_cast<int>(kMaxMoveY); ++sy) {
                for (int sx = -static_cast<int>(kMaxMoveX); sx <= static_cast<int>(kMaxMoveX); ++sx) {
                    unsigned overlap = 0;
                    for (const std::uint32_t cell : c.cells) {
                        overlap += bit_before(static_cast<int>(cell % kFrameWidth) - sx,
                                              static_cast<int>(cell / kFrameWidth) - sy, c.player)
                                       ? 1u
                                       : 0u;
                    }
                    // the most overlap; of equal ones the smallest move
                    if (overlap > best.overlap ||
                        (overlap == best.overlap && overlap > 0 &&
                         std::abs(sx) + 2 * std::abs(sy) < std::abs(best.shift_x) + 2 * std::abs(best.shift_y))) {
                        best = {overlap, sx, sy, i, j};
                    }
                }
            }
            // the two must be alike: half of the larger one is shared (a ghost that becomes a score is a new thing)
            const std::size_t larger = std::max(c.cells.size(), p.cells.size());
            if (best.overlap * 2 >= larger && best.overlap > 0) {
                pairs.push_back(best);
            }
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair &a, const Pair &b) { return a.overlap > b.overlap; });
    std::vector<std::uint8_t> used(previous_sprites_.size(), 0);
    paired_ = unpaired_ = 0;
    for (const Pair &p : pairs) {
        Sprite &c = current_sprites_[p.now];
        if (c.paired || used[p.before] != 0) {
            continue;
        }
        c.paired = true;
        used[p.before] = 1;
        c.move_x = p.shift_x;
        c.move_y = p.shift_y;
        {
            // the drawn position follows the real one with a lag: drawn(n) = drawn(n-1) + k (real(n) - drawn(n-1))
            const Sprite &q = previous_sprites_[p.before];
            const auto lag_after = [&](double before, double move) {
                const double lag = (1.0 - smoothing_) * (before - move);
                return lag < -8.0 ? -8.0 : lag > 8.0 ? 8.0 : lag;
            };
            c.prev_lag_x = q.lag_x;
            c.prev_lag_y = q.lag_y;
            c.lag_x = lag_after(q.lag_x, p.shift_x);
            c.lag_y = lag_after(q.lag_y, p.shift_y);
        }
        // what this sprite has that the previous one had not, and the reverse
        const Sprite &b = previous_sprites_[p.before];
        const auto before_has = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < static_cast<int>(kFrameWidth) && y < static_cast<int>(kFrameHeight) &&
                   ((previous_.sprites[y][x] >> c.player) & 1u) != 0;
        };
        const auto now_has = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < static_cast<int>(kFrameWidth) && y < static_cast<int>(kFrameHeight) &&
                   ((current_.sprites[y][x] >> c.player) & 1u) != 0;
        };
        std::vector<std::uint32_t> solid;
        for (const std::uint32_t cell : c.cells) {
            const int x = static_cast<int>(cell % kFrameWidth), y = static_cast<int>(cell / kFrameWidth);
            (before_has(x - p.shift_x, y - p.shift_y) ? solid : c.fresh).push_back(cell);
        }
        c.cells = std::move(solid);
        for (const std::uint32_t cell : b.cells) {
            const int x = static_cast<int>(cell % kFrameWidth), y = static_cast<int>(cell / kFrameWidth);
            if (!now_has(x + p.shift_x, y + p.shift_y)) {
                c.faded.push_back(cell);
                c.faded_colour.push_back(previous_.sprite_colour[c.player][y][x]);
            }
        }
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
        std::uint8_t alpha; // 255: solid; less: a pixel fading in or out
    };
    static std::vector<Entry> entries;
    entries.clear();
    // one pixel of the machine's picture of a sprite, `kScale` squared canvas pixels, at the offset
    const auto add = [&](unsigned x, unsigned y, int ox, int oy, unsigned player, std::uint8_t colour,
                         std::uint8_t alpha) {
        for (unsigned j = 0; j < kScale; ++j) {
            const int cy = static_cast<int>(y * kScale + j) + oy;
            if (cy < 0 || cy >= static_cast<int>(kCanvasHeight)) {
                continue;
            }
            for (unsigned i = 0; i < kScale; ++i) {
                const int cx = static_cast<int>(x * kScale + i) + ox;
                if (cx >= 0 && cx < static_cast<int>(kCanvasWidth)) {
                    entries.push_back({static_cast<std::uint32_t>(cy) * kCanvasWidth + static_cast<std::uint32_t>(cx),
                                       static_cast<std::uint8_t>(player), colour, alpha});
                }
            }
        }
    };
    const std::uint8_t fade_in = t >= 1.0 ? 255 : static_cast<std::uint8_t>(std::lround(t * 254.0)),
                       fade_out = t <= 0.0 ? 255 : static_cast<std::uint8_t>(std::lround((1.0 - t) * 254.0));
    for (const Sprite &s : current_sprites_) {
        // a paired sprite is drawn back along its move by the part of the way still to go
        const double dx = s.paired ? -(1.0 - t) * s.move_x + (1.0 - t) * s.prev_lag_x + t * s.lag_x : 0;
        const double dy = s.paired ? -(1.0 - t) * s.move_y + (1.0 - t) * s.prev_lag_y + t * s.lag_y : 0;
        const int ox = static_cast<int>(std::lround(dx * kScale)), oy = static_cast<int>(std::lround(dy * kScale));
        for (const std::uint32_t cell : s.cells) {
            const unsigned x = cell % kFrameWidth, y = cell / kFrameWidth;
            add(x, y, ox, oy, s.player, current_.sprite_colour[s.player][y][x], 255);
        }
        // the shape changes (a mouth opening or closing) fade: what the sprite gains fades in, what it loses fades out,
        // along the move
        for (const std::uint32_t cell : s.fresh) {
            const unsigned x = cell % kFrameWidth, y = cell / kFrameWidth;
            add(x, y, ox, oy, s.player, current_.sprite_colour[s.player][y][x], fade_in);
        }
        const int fx = static_cast<int>(std::lround((dx + s.move_x) * kScale)),
                  fy = static_cast<int>(std::lround((dy + s.move_y) * kScale));
        for (std::size_t k = 0; k < s.faded.size() && fade_out > 0; ++k) {
            const unsigned x = s.faded[k] % kFrameWidth, y = s.faded[k] / kFrameWidth;
            add(x, y, fx, fy, s.player, s.faded_colour[k], fade_out);
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.index < b.index; });
    for (std::size_t i = 0; i < entries.size();) {
        std::size_t end = i;
        unsigned solid_bits = 0, all_bits = 0;
        std::uint8_t solid_colours[5] = {}, all_colours[5] = {};
        unsigned fade = 0;
        while (end < entries.size() && entries[end].index == entries[i].index) {
            const Entry &e = entries[end];
            all_bits |= 1u << e.player;
            all_colours[e.player] = e.colour;
            if (e.alpha == 255) {
                solid_bits |= 1u << e.player;
                solid_colours[e.player] = e.colour;
            } else {
                fade = std::max<unsigned>(fade, e.alpha);
            }
            ++end;
        }
        const unsigned cx = entries[i].index % kCanvasWidth / kScale, cy = entries[i].index / kCanvasWidth / kScale;
        const std::uint8_t priority = current_.priority[cy];
        const unsigned pf = current_.pf_class[cy][cx];
        const std::uint8_t background = current_.background[cy][cx];
        const std::uint32_t solid = solid_bits != 0 || fade == 0
                                        ? rgb_of(compose_pixel(priority, solid_bits, pf, background, solid_colours))
                                        : base_[entries[i].index];
        if (fade == 0 || solid_bits == all_bits) {
            out[entries[i].index] = solid;
        } else {
            const std::uint32_t full = rgb_of(compose_pixel(priority, all_bits, pf, background, all_colours));
            const std::uint32_t under = solid_bits != 0 ? solid : base_[entries[i].index];
            const auto mix = [&](unsigned shift) {
                const unsigned a = (under >> shift) & 0xFF, b = (full >> shift) & 0xFF;
                return (a * (255 - fade) + b * fade + 127) / 255;
            };
            out[entries[i].index] = mix(16) << 16 | mix(8) << 8 | mix(0);
        }
        i = end;
    }
}

} // namespace pm::hw
