#pragma once
// The frame driver (Stage 80, Step 52): the core, the firmware's part of the interrupts and the hardware subsystems as
// one machine that runs a video frame at a time. It is the contract of `docs/external-interface.md` section 1.2 as
// code, in the order the original machine runs it (checked against Altirra, `tests/test_machine.cpp`):
//
//   vertical blank (scan line 248): the frame counter RTCLOK, the pots into `$11-$18`, the shadows (display list,
//   DMACTL, the
//       nine colours) into the chips unless CRITIC is set, then the game's deferred handler `$85D1`;
//   the main pass: `main_pass` (title or game step) with the hardware reads of the model (collisions, RANDOM); when the
//   game
//       step asks for the intermission, the following frames run `intermission_step` instead of a pass until it is
//       done;
//   the display-list interrupts, one at the last scan line of each display-list instruction that has the interrupt bit,
//       through the vector the game keeps at `$0206` (the game's three handlers);
//   the picture (`Video`) from the registers, the RAM and the timed writes of the frame, and the sound (`Audio`) from
//   the
//       pass's POKEY writes.
//
// A key (the translated code `$00-$0F`) arrives instead of the deferred handler of its frame: the START key starts a
// new game, RESET the start-up again. The firmware's screen saver (every colour rotated by the frame counter once
// ATRACT has reached `$80`: the game resets it every pass, so it shows only while the game is paused) is modelled. Not
// modelled (the game does not need it, or no capture shows it): the key repeat, CRITIC set by the game.
#include <cstddef>
#include <cstdint>

#include "pm/core.hpp"
#include "pm/hw/audio.hpp"
#include "pm/hw/hardware.hpp"
#include "pm/hw/shadow.hpp"
#include "pm/hw/video.hpp"
#include "pm/intermission/intermission.hpp"
#include "pm/main_loop/main_loop.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::hw {

constexpr std::uint8_t kNoKey = 0xFF;

class Machine {
  public:
    // `firmware` is the 2 KB of the console's `$F800-$FFFF` (the status line's character set, and the code the timing
    // shadow runs), kept by the caller, or null (tests without the file): the font is then blank, the shadow does not
    // run and RANDOM is the model of the frame number.
    Machine(const Tables &tables, const std::uint8_t *firmware, const Pokey &random_start = Pokey());
    Machine(const Machine &) = delete; // `firmware_` may point into the machine
    Machine &operator=(const Machine &) = delete;

    // The power-on: every part of the machine as new. The console's firmware runs in the timing shadow from the reset
    // vector to the hand-over to the cartridge (the RAM it leaves is the core's start); without the firmware's code the
    // RAM is zero and the model of RANDOM replaces the shadow.
    void power_on();
    // The power-on from a RAM image given as the firmware's hand-over (16 KB); the shadow does not run (there was no
    // start-up to follow).
    void power_on(const Ram &entry);

    // One video frame. `samples` (or null) receives up to `capacity` signed 16-bit samples of the frame's sound; the
    // number written is returned.
    std::size_t run_frame(const Input &input, std::uint8_t key, std::int16_t *samples, std::size_t capacity);

    // RANDOM: the timing shadow (`shadow.hpp`) runs the original program beside the core from the hand-over of the
    // firmware, a video frame at a time, and gives the pass the value the original read at the cycle it read it.
    // `false` leaves RANDOM to the model of the frame number (`set_pass_frame`), for the tests that compare the model
    // with the shadow.
    void use_shadow(bool on) { shadow_on_ = on; }
    // The frame's sound again at `Audio::kHqFactor` times the rate, for the program's output filter (the samples of
    // `run_frame` are the same with or without it).
    void enable_hq_audio(bool on) { audio_.enable_hq(on); }
    const std::vector<std::int16_t> &hq_audio() const { return audio_.hq_samples(); }
    // A game is in play (past the title, the labels and the start jingle, no board clear, death or intermission).
    bool in_play() const {
        return ram_.title_state == 0 && ram_.var_0028 == 0 && ram_.var_0029 != 0 && ram_.var_002c == 0 &&
               ram_.board_cleared == 0 && ram_.death_phase == 0 && !in_intermission_;
    }
    bool on_title() const { return ram_.title_state != 0; }
    // A game is running, from START to its game over, the labels, jingle and deaths included.
    bool in_game() const { return started() && !on_title(); }
    // Plays intermission 1, 2 or 3 now: the board counts as cleared on the level that has that intermission (1, 4 or
    // 8), so the game's own board-clear sequence runs and then the movie. Only in play (`in_play`); the timing shadow
    // is switched off (the state no longer follows the original's). Returns whether it was started.
    bool play_intermission(unsigned n) {
        if (n < 1 || n > 3 || !in_play()) {
            return false;
        }
        shadow_on_ = false;
        ram_.level_count[ram_.current_player] = n == 1 ? 1 : n == 2 ? 4 : 8;
        ram_.board_cleared = 1;
        ram_.clear_phase = 0;
        return true;
    }
    bool in_intermission() const { return in_intermission_; }
    bool shadow_agrees_with_core()
        const; // the RAM of the shadow and of the core (the shadow is a frame behind the pot reads: see the test)
    const Shadow &shadow() const { return shadow_; }
    bool shadow_on() const { return shadow_on_; }
    // The original has reached its main loop (its first pass has started): earlier the cartridge is still starting up,
    // no key is taken and the core's state is that of the first pass. Always true without the shadow.
    bool started() const { return !shadow_on_ || shadow_started_; }
    // The core's state is a state of the original's: started, and not waiting for the original to finish the start of a
    // game.
    bool settled() const { return started() && !start_pending_; }
    // The number of the video frame (from power-on) whose vertical blank the next `run_frame` runs.
    std::uint64_t next_vbi_frame() const { return shadow_frame_; }
    // The value of RANDOM the shadow found the last frame's pass reading (valid when `random_read()`).
    bool random_read() const { return shadow_random_; }
    std::uint8_t random_value() const { return shadow_random_value_; }

    // For replays without the shadow: the frame in which the next pass reads RANDOM, counted from the power-on of the
    // machine the random start state belongs to (a pass that outlasts a frame is not modelled by the model).
    void set_pass_frame(std::uint64_t frame) { hardware_.set_frame(frame); }

    // The firmware's screen saver: a colour as the vertical blank writes it to the chip.
    static std::uint8_t attract_colour(std::uint8_t shadow, bool attract, std::uint8_t rtclok_high);

    const Ram &ram() const { return ram_; }
    const Frame &picture() const { return frame_; }
    // The picture's layers (the playfield alone, the sprites) of the last frame, when `enable_layers` was called: for
    // smooth motion.
    void enable_layers(bool on) { layers_on_ = on; }
    const Layers &layers() const { return layers_; }
    const Video &video() const { return video_; }

    // Changes a byte of the RAM between frames, as the debugger does in the captures (a test of scripted situations).
    void poke(std::uint16_t address, std::uint8_t value) {
        ram_at_(address) = value;
        shadow_.poke(address, value);
    }
    std::uint64_t frames() const { return frames_; }

  private:
    std::uint8_t &ram_at_(std::uint16_t address) { return reinterpret_cast<std::uint8_t *>(&ram_)[address & 0x3FFF]; }
    void firmware_tick(const Input &input);
    void firmware_shadows();
    void apply(const Output &out);
    void run_start_game(Output &out);
    bool run_movie(Output &out);
    void run_display_list_interrupts(TimedWrite *events, std::size_t &count, std::size_t capacity);

    void run_shadow(const Input &input, std::uint8_t key);
    void start_core(const Ram &entry);

    const Pokey random_start_;
    const Tables &tables_;
    std::uint8_t font_[2048] = {};
    const std::uint8_t *firmware_;
    Ram ram_{};
    Hardware hardware_;
    Video video_;
    Audio audio_;
    Frame frame_{};
    Layers layers_{};
    bool layers_on_ = false;
    main_loop::StartResume start_;
    intermission::Resume movie_;
    bool in_intermission_ = false;
    std::uint64_t frames_ = 0;
    Shadow shadow_;
    bool shadow_on_ = true;
    std::uint64_t shadow_frame_ = 0; // the frame (counted from the power-on) whose vertical blank the shadow runs next
    bool shadow_pass_ = false;       // the shadow started the main pass in the window it ran last
    bool start_pending_ = false;     // START was pressed and the original has not yet reached its main loop again
    bool shadow_started_ = false;
    bool shadow_random_ = false;
    std::uint8_t shadow_random_value_ = 0; // ... and read RANDOM in it
};

} // namespace pm::hw
