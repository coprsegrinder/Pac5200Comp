#pragma once
// Smooth motion (Step 59): the game updates 59.92 times a second and that cannot change (its logic and its RANDOM
// depend on it), but a display can show more pictures. The interpolator takes the two newest frames of the machine,
// finds the moving sprites in them (the four players, each with its missile, as connected groups of pixels), pairs each
// sprite of the newest frame with the one of the previous frame that is nearest and alike, and draws pictures in
// between with every paired sprite part of the way from where it was to where it is. The playfield (the maze, the dots,
// the text) is never moved; what the sprites cover or uncover comes from the playfield layer of the newest frame, and
// the priority between sprites and playfield is GTIA's, as in the machine's own picture. The picture is drawn on a
// canvas `kScale` times as fine as the machine's, so that a sprite can stand between two of the machine's pixels. At
// `t` = 1 the picture is exactly the newest frame, enlarged.
#include <cstdint>
#include <vector>

#include "pm/hw/video.hpp"

namespace pm::hw {

class Interpolator {
  public:
    Interpolator() = default;
    Interpolator(const Interpolator &) = delete; // the layers are referred to by the members
    Interpolator &operator=(const Interpolator &) = delete;
    static constexpr unsigned kScale = 4;
    static constexpr unsigned kCanvasWidth = kFrameWidth * kScale;
    static constexpr unsigned kCanvasHeight = kFrameHeight * kScale;

    // A group of connected pixels of one player: its pixels, its box, and where it came from.
    struct Sprite {
        unsigned player = 0;
        unsigned left = 0, top = 0, right = 0, bottom = 0; // the box, inclusive, in pixels of the machine's picture
        std::vector<std::uint32_t> cells;                  // y * kFrameWidth + x of every pixel
        // of a paired sprite: the pixels the previous frame's sprite did not have (they fade in) and the previous
        // sprite's pixels that this one lacks (they fade out), the latter as a cell of the previous frame and its
        // colour; both found with the sprite's move
        std::vector<std::uint32_t> fresh;
        std::vector<std::uint32_t> faded;
        std::vector<std::uint8_t> faded_colour;
        bool paired = false;
        double move_x = 0, move_y = 0; // from the paired sprite of the previous frame, in the machine's pixels
        // how far the drawn sprite lags behind its real place (smoothing), now and in the previous frame
        double lag_x = 0, lag_y = 0, prev_lag_x = 0, prev_lag_y = 0;
    };

    // The machine's newest frame (and its layers): the previous newest becomes the previous.
    // `follow` false (the intermissions, where the game moves parts of the playfield too, which are not followed):
    // no sprite is paired, every picture between is the newest frame as the machine drew it.
    void push(const Layers &layers, bool follow = true);

    // The picture `t` of the way from the previous frame to the newest, `kCanvasWidth` x `kCanvasHeight` pixels of
    // 0x00RRGGBB.
    void compose(double t, std::uint32_t *out) const;

    // Smoothing of a sprite's motion over several frames: each frame the drawn position moves this part (0 to 1) of the
    // way to the real one. 1 draws the real positions exactly (the default); a smaller value spreads the uneven steps
    // the game makes (a step in one frame, a rest in the next) over a few frames, at the cost of a lag of about
    // (1 - k) / k frames of motion.
    void set_smoothing(double k) { smoothing_ = k < 0.05 ? 0.05 : k > 1 ? 1 : k; }
    bool ready() const { return frames_ > 0; }
    const std::vector<Sprite> &sprites() const { return current_sprites_; }
    // How many sprites of the newest frame found a partner in the previous one, and how many did not.
    unsigned paired() const { return paired_; }
    unsigned unpaired() const { return unpaired_; }

  private:
    static void find_sprites(const Layers &layers, std::vector<Sprite> &out);

    std::vector<Layers> store_ = std::vector<Layers>(2); // on the heap: a Layers is 700 KB
    Layers &current_ = store_[0];
    std::vector<Sprite> current_sprites_;
    std::vector<Sprite> previous_sprites_;
    Layers &previous_ = store_[1];
    std::vector<std::uint32_t> base_; // the playfield layer of the newest frame on the canvas
    unsigned frames_ = 0;
    double smoothing_ = 1.0;
    unsigned paired_ = 0, unpaired_ = 0;
};

} // namespace pm::hw
