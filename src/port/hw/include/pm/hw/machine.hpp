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
// new game, RESET the start-up again. Not modelled (the game does not need it, or no capture shows it): the
// attract-mode colour rotation of the firmware, the key repeat, CRITIC set by the game.
#include <cstddef>
#include <cstdint>

#include "pm/core.hpp"
#include "pm/hw/audio.hpp"
#include "pm/hw/hardware.hpp"
#include "pm/hw/video.hpp"
#include "pm/intermission/intermission.hpp"
#include "pm/main_loop/main_loop.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::hw {

constexpr std::uint8_t kNoKey = 0xFF;

class Machine {
  public:
    // `firmware` is the 2 KB of the console's `$F800-$FFFF` (the status line's character set) or null: the font built
    // into the port (`console_font.hpp`) is then used.
    Machine(const Tables &tables, const std::uint8_t *firmware, const Pokey &random_start = Pokey());
    Machine(const Machine &) = delete; // `firmware_` may point into the machine
    Machine &operator=(const Machine &) = delete;

    // The power-on: every part of the machine as new, the RAM as the firmware leaves it at the hand-over (16 KB), then
    // the cartridge's start-up and the start of a game up to the main loop.
    void power_on(const Ram &entry);

    // One video frame. `samples` (or null) receives up to `capacity` signed 16-bit samples of the frame's sound; the
    // number written is returned.
    std::size_t run_frame(const Input &input, std::uint8_t key, std::int16_t *samples, std::size_t capacity);

    // For replays: the frame in which the next pass reads RANDOM, counted from the power-on of the machine the random
    // start state belongs to (a pass that outlasts a frame is not modelled, so the machine cannot count the frames
    // itself).
    void set_pass_frame(std::uint64_t frame) { hardware_.set_frame(frame); }

    const Ram &ram() const { return ram_; }
    const Frame &picture() const { return frame_; }
    const Video &video() const { return video_; }

    // Changes a byte of the RAM between frames, as the debugger does in the captures (a test of scripted situations).
    void poke(std::uint16_t address, std::uint8_t value) { ram_at_(address) = value; }
    std::uint64_t frames() const { return frames_; }

  private:
    std::uint8_t &ram_at_(std::uint16_t address) { return reinterpret_cast<std::uint8_t *>(&ram_)[address & 0x3FFF]; }
    void firmware_tick(const Input &input);
    void firmware_shadows();
    void apply(const Output &out);
    void run_start_game(Output &out);
    bool run_movie(Output &out);
    void run_display_list_interrupts(TimedWrite *events, std::size_t &count, std::size_t capacity);

    const Pokey random_start_;
    const Tables &tables_;
    std::uint8_t font_[2048] = {};
    const std::uint8_t *firmware_;
    Ram ram_{};
    Hardware hardware_;
    Video video_;
    Audio audio_;
    Frame frame_{};
    main_loop::StartResume start_;
    intermission::Resume movie_;
    bool in_intermission_ = false;
    std::uint64_t frames_ = 0;
};

} // namespace pm::hw
