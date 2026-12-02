#include "pm/hw/machine.hpp"

#include <cstring>

#include "pm/boot/boot.hpp"
#include "pm/hardware.hpp"
#include "pm/hw/console_font.hpp"
#include "pm/interrupts/interrupts.hpp"
#include "pm/ram_access.hpp"

namespace pm::hw {

namespace {

constexpr std::uint16_t kRtclokHigh = 0x01;
constexpr std::uint16_t kRtclokLow = 0x02;
constexpr std::uint16_t kCritic = 0x03;
constexpr std::uint16_t kAtract = 0x04;
constexpr std::uint16_t kShadowDlist = 0x05;
constexpr std::uint16_t kShadowDmactl = 0x07;
constexpr std::uint16_t kShadowColours = 0x08; // PCOLR0-3, COLOR0-3, COLOR4 (`$08-$10`)
constexpr std::uint16_t kPots = 0x11;
constexpr std::uint16_t kVdslst = 0x0206;
constexpr std::uint16_t kHandlerGame = 0x854F;
constexpr std::uint16_t kHandlerTitle = 0x85A2;
constexpr std::uint16_t kHandlerIntermission = 0x751C;
constexpr std::uint16_t kScanLinePass =
    250; // the pass runs from the vertical blank on: its sound writes are stamped here
constexpr std::uint16_t kCycleBeforeWait =
    30; // a display-list handler's writes before its first WSYNC (scan line cycle)
constexpr std::uint16_t kCycleAfterWait = 108; // and the writes after a WSYNC (the end of a scan line)
// a handler that does not wait writes its first register here, then every 10 cycles
constexpr std::uint16_t kCycleNoWait = 81;
constexpr std::size_t kMaxEvents = 256;

// The console's start-up: the processor starts at the reset vector in the RAM pattern Altirra's machine has at power-on
// (four bytes of `$FF`, four of `$00`), two frames after the clock's zero (where the hand-over to the cartridge lands
// on frame 260 as in Altirra), and hands over at the cartridge's start address (the header's, `$8386` in this
// cartridge) with the controllers' pots at `$E4` (nothing plugged in).
constexpr std::uint64_t kPowerOnCycle = 2 * kFrameCycles;
constexpr std::uint16_t kCartridgeStart = 0x8386;
constexpr unsigned kMaxStartUpFrames = 400;
constexpr std::uint16_t kKeyHandlerEntry = 0x85E5;
constexpr std::uint16_t kDeferredHandler = 0x85D1;
constexpr std::uint16_t kPassStart = 0x850F;
constexpr std::uint16_t kRandomReadNext = 0x9A4A; // the instruction after the game's read of RANDOM (the ghost targets)

// What the shadow's run of one frame reports to the machine.
class FrameObserver final : public ShadowObserver {
  public:
    const Shadow *shadow = nullptr;
    std::uint8_t key = kNoKey; // the key to deliver at the next deferred handler
    bool pass_started = false;
    bool random_seen = false;
    std::uint8_t random = 0;

    void boundary(Cpu6502 &cpu, std::uint64_t) override {
        if (key != kNoKey &&
            cpu.pc == kDeferredHandler) { // the key arrives instead of the deferred handler of its frame
            cpu.a = key;
            key = kNoKey;
            cpu.pc = kKeyHandlerEntry;
        }
    }
    void instruction(std::uint16_t pc, std::uint64_t) override { pass_started = pass_started || pc == kPassStart; }
    void random_read(std::uint64_t cycle) override {
        if (!random_seen && shadow->cpu().pc == kRandomReadNext) {
            random_seen = true;
            random = shadow->random_at(cycle);
        }
    }
};

bool is_video_register(std::uint16_t address) {
    return (address >= 0xC000 && address < 0xC020) || (address >= 0xD400 && address < 0xD410);
}

} // namespace

Machine::Machine(const Tables &tables, const std::uint8_t *firmware, const Pokey &random_start)
    : random_start_(random_start), tables_(tables), firmware_(firmware), hardware_(random_start),
      shadow_(tables, firmware != nullptr ? firmware : font_) {
    if (firmware_ == nullptr) {
        std::memcpy(font_, kConsoleFirmware, sizeof font_);
        firmware_ = font_;
        shadow_on_ = kConsoleFirmwarePresent; // without the firmware's code the shadow cannot run
    }
}

void Machine::apply(const Output &out) {
    for (unsigned i = 0; i < out.count; ++i) {
        video_.write(out.writes[i].address, out.writes[i].value);
    }
}

void Machine::run_start_game(Output &out) {
    start_ = main_loop::StartResume();
    // the real machine waits one vertical blank inside `$8497`: its handler clears `FrameWait`
    while (main_loop::start_game(ram_, tables_, start_, out) == main_loop::StartStatus::kWaiting) {
        interrupts::vertical_blank(ram_, out);
    }
}

// The firmware's start-up, run by the timing shadow from the reset vector to the hand-over: the RAM it leaves.
class HandOverObserver final : public ShadowObserver {
  public:
    bool reached = false;
    void boundary(Cpu6502 &cpu, std::uint64_t) override { reached = reached || cpu.pc == kCartridgeStart; }
    void instruction(std::uint16_t, std::uint64_t) override {}
    bool stop() const override { return reached; }
};

void Machine::power_on() {
    static Ram power_on_ram;
    for (unsigned i = 0; i < sizeof power_on_ram; ++i) {
        reinterpret_cast<std::uint8_t *>(&power_on_ram)[i] = (i & 4u) == 0 ? 0xFF : 0x00;
    }
    if (!shadow_on_) { // without the firmware's code: the RAM as it would be left, zeros (the game needs nothing from
                       // it)
        power_on(Ram());
        return;
    }
    Cpu6502 cpu;
    cpu.pc = static_cast<std::uint16_t>(firmware_[0x7FC] | firmware_[0x7FD] << 8);
    const std::uint8_t no_sticks[8] = {0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4};
    shadow_.set_pots(no_sticks);
    shadow_.set_random_origin(random_start_.state());
    shadow_.start(power_on_ram, cpu, ShadowAntic(), kPowerOnCycle);
    HandOverObserver observer;
    for (std::uint64_t frame = 3; frame < kMaxStartUpFrames && !observer.reached; ++frame) {
        shadow_.run(frame * kFrameCycles, &observer);
    }
    if (!observer.reached) { // the firmware does not hand over (not the 5200's): the model alone
        shadow_on_ = false;
        power_on(Ram());
        return;
    }
    start_core(shadow_.ram());
    shadow_frame_ = shadow_.cycle() / kFrameCycles + 1; // the hand-over is after the vertical blank of its frame
    shadow_pass_ = false;
    shadow_started_ = false;
    shadow_random_ = false;
}

void Machine::power_on(const Ram &entry) {
    shadow_on_ =
        false; // the RAM is given: the original's start-up did not run, there is nothing for the shadow to follow
    start_core(entry);
}

// The core's start from the RAM the firmware hands over: the cartridge's start-up and the start of a game up to the
// main loop.
void Machine::start_core(const Ram &entry) {
    std::memcpy(&ram_, &entry, sizeof ram_);
    hardware_ = Hardware(random_start_);
    video_ = Video();
    audio_ = Audio();
    frame_ = Frame();
    start_ = main_loop::StartResume();
    Output out = {};
    boot::boot(ram_, tables_, out, true);
    run_start_game(out);
    apply(out);
    for (unsigned i = 0; i < out.count; ++i) {
        audio_.write(out.writes[i].address, out.writes[i].value);
    }
    in_intermission_ = false;
    movie_ = intermission::Resume();
    start_pending_ = false;
    frames_ = 0;
}

// One step of the intermission up to its next wait; true when it ended (and the pass that called it is finished).
bool Machine::run_movie(Output &out) {
    if (intermission::intermission_step(ram_, tables_, movie_, out) != intermission::Status::kDone) {
        return false;
    }
    main_loop::finish_intermission(ram_);
    main_loop::finish_pass(ram_);
    in_intermission_ = false;
    movie_ = intermission::Resume();
    return true;
}

void Machine::firmware_tick(const Input &input) {
    std::uint8_t &low = ram_at(ram_, kRtclokLow);
    low = static_cast<std::uint8_t>(low + 1);
    if (low == 0) { // the firmware: `inc $02; bne; inc $04; inc $01`
        ram_at(ram_, kAtract) = static_cast<std::uint8_t>(ram_at(ram_, kAtract) + 1);
        ram_at(ram_, kRtclokHigh) = static_cast<std::uint8_t>(ram_at(ram_, kRtclokHigh) + 1);
    }
    for (unsigned i = 0; i < 8; ++i) {
        ram_at(ram_, static_cast<std::uint16_t>(kPots + i)) = input.pots[i];
    }
}

std::uint8_t Machine::attract_colour(std::uint8_t shadow, bool attract, std::uint8_t rtclok_high) {
    return attract ? static_cast<std::uint8_t>((shadow ^ rtclok_high) & 0xF6) : shadow;
}

// The firmware's vertical blank after the frame counter (`$FCC5-$FCF1`): shadows into the chips; once ATRACT (`$04`,
// counted up every 256 frames and reset by the game) has reached `$80` every colour is rotated by the frame counter
// (the screen saver) and ATRACT stays at `$80`.
void Machine::firmware_shadows() {
    video_.write(0xD402, ram_at(ram_, kShadowDlist));
    video_.write(0xD403, ram_at(ram_, kShadowDlist + 1));
    video_.write(0xD400, ram_at(ram_, kShadowDmactl));
    if ((ram_at(ram_, kAtract) & 0x80) != 0) {
        ram_at(ram_, kAtract) = 0x80;
    }
    const bool attract = ram_at(ram_, kAtract) >= 0x80;
    const std::uint8_t clock = ram_at(ram_, kRtclokHigh);
    for (unsigned k = 0; k < 9; ++k) { // PCOLR0-3 and COLOR0-3 to COLPM0-3 and COLPF0-3, COLOR4 to COLBK
        video_.write(static_cast<std::uint16_t>(0xC012 + k),
                     attract_colour(ram_at(ram_, static_cast<std::uint16_t>(kShadowColours + k)), attract, clock));
    }
}

// The shadow runs from the end of the last window to the start of scan line 248 of the next frame: the vertical blank
// of this frame, the pass it starts and (if the pass outlasts the frame) the rest of it.
void Machine::run_shadow(const Input &input, std::uint8_t key) {
    FrameObserver observer;
    observer.shadow = &shadow_;
    observer.key = key;
    shadow_.set_pots(input.pots);
    shadow_.run((shadow_frame_ + 1) * kFrameCycles + 248ull * kLineCycles, &observer);
    ++shadow_frame_;
    shadow_pass_ = observer.pass_started;
    shadow_started_ = shadow_started_ || observer.pass_started;
    shadow_random_ = observer.random_seen;
    if (observer.random_seen) {
        shadow_random_value_ = observer.random;
        hardware_.set_random(observer.random);
    }
}

bool Machine::shadow_agrees_with_core() const { return std::memcmp(&shadow_.ram(), &ram_, sizeof ram_) == 0; }

void Machine::run_display_list_interrupts(TimedWrite *events, std::size_t &count, std::size_t capacity) {
    static LineInfo lines[kEndDisplayLine];
    for (LineInfo &l : lines) {
        l = LineInfo();
    }
    const Memory memory{&ram_, &tables_, firmware_};
    walk_display_list(memory,
                      static_cast<std::uint16_t>(ram_at(ram_, kShadowDlist) | ram_at(ram_, kShadowDlist + 1) << 8),
                      lines, ram_at(ram_, kShadowDmactl) & 3u);
    for (unsigned line = kFirstDisplayLine; line < kEndDisplayLine; ++line) {
        if (!lines[line].dli) {
            continue;
        }
        const std::uint16_t vector = static_cast<std::uint16_t>(ram_at(ram_, kVdslst) | ram_at(ram_, kVdslst + 1) << 8);
        Output out = {};
        out.scan_line = static_cast<std::uint16_t>(line);
        if (vector == kHandlerGame) {
            interrupts::dli_game(ram_, out);
        } else if (vector == kHandlerTitle) {
            interrupts::dli_title(ram_, tables_, out);
        } else if (vector == kHandlerIntermission) {
            interrupts::dli_intermission(ram_, tables_, out);
        } else {
            continue;
        }
        // Where the handler's writes happen (measured in Altirra, F-393): the interrupt starts at the first scan line
        // of the last line `line` of the instruction; the handler waits for the end of a scan line (WSYNC) between its
        // groups of writes, and a group is written at the end of the line the wait ended. The game's handler writes
        // CHBASE first, after a wait that its log does not show (the write is at the end of `line`); a handler without
        // any wait writes in the middle of the line.
        bool has_wait = false;
        for (unsigned i = 0; i < out.count; ++i) {
            has_wait = has_wait || out.writes[i].address == kWsync;
        }
        unsigned group = has_wait && out.count > 0 && out.writes[0].address != kWsync ? 1 : 0;
        unsigned slot = 0;
        for (unsigned i = 0; i < out.count; ++i) {
            const RegisterWrite &w = out.writes[i];
            if (w.address == kWsync) {
                ++group;
            } else if (is_video_register(w.address) && count < capacity) {
                std::uint16_t cycle = kCycleAfterWait;
                if (!has_wait) {
                    cycle = static_cast<std::uint16_t>(kCycleNoWait + 10 * slot++);
                    cycle = cycle > 113 ? 113 : cycle;
                } else if (group == 0) {
                    cycle = kCycleBeforeWait;
                }
                events[count++] = {static_cast<std::uint16_t>(line + (group == 0 ? 0 : group - 1)), cycle, w.address,
                                   w.value};
            }
        }
    }
}

std::size_t Machine::run_frame(const Input &input, std::uint8_t key, std::int16_t *samples, std::size_t capacity) {
    Output out = {};
    out.scan_line = kScanLinePass;
    if (shadow_on_) {
        if (!shadow_started_) {
            key = kNoKey; // the cartridge is still starting up: nothing reads the keys yet
        }
        run_shadow(input, key);
    }
    firmware_tick(input);
    bool ran_pass = false;
    interrupts::KeyAction action = interrupts::KeyAction::kNone;
    if (key != kNoKey) {
        firmware_shadows();
        action = interrupts::key_event(ram_, key);
    }
    if (action != interrupts::KeyAction::kNone) { // START or RESET replace the rest of the frame (the ROM jumps away)
        if (action == interrupts::KeyAction::kReset) {
            boot::boot(ram_, tables_, out, false);
            shadow_on_ =
                false; // the firmware starts over: the shadow (which started at the first hand-over) does not follow
        }
        in_intermission_ = false;
        movie_ = intermission::Resume();
        if (shadow_on_) {
            start_pending_ = true; // the original takes more than a frame over the start; the core does it when its
                                   // first pass starts
        } else {
            run_start_game(out);
        }
    } else if (key != kNoKey && shadow_on_) {
        // any key enters the key handler instead of the deferred handler of its frame: no pass is started in it (the
        // handler does not clear FrameWait)
    } else if (start_pending_ && !shadow_pass_) {
        // the original is starting the game: its start-up has not reached the main loop yet, the core waits; the
        // vertical blank still runs every frame (it clears the display list interrupts' step: without it the step
        // climbs past the handler's last group and the handler writes zero to GRACTL, which hides the players)
        if (ram_at(ram_, kCritic) == 0) {
            firmware_shadows();
            interrupts::vertical_blank(ram_, out);
        }
    } else {
        const bool starting = start_pending_;
        start_pending_ = false;
        if (starting) {
            run_start_game(out);
        } else if (ram_at(ram_, kCritic) == 0) {
            firmware_shadows();
            interrupts::vertical_blank(ram_, out);
        }
        const HardwareReads reads = hardware_.reads();
        // The main loop starts a pass whenever FrameWait is clear. The vertical blank clears it; a pass re-arms it at
        // its start. A pass that ends inside the frame it began in therefore waits for the next vertical blank, but the
        // end of an intermission (whose last wait returned at the vertical blank) leaves it clear: the next pass
        // follows at once, in the same frame (F-402). With the shadow, a pass runs in the frames the original started
        // one in.
        bool pass_due = !in_intermission_ && (!shadow_on_ || shadow_pass_);
        if (in_intermission_ && run_movie(out)) {
            pass_due = true;
        }
        if (pass_due && main_loop::main_pass(ram_, tables_, reads, out) == main_loop::StepResult::kIntermission) {
            in_intermission_ = true;
            movie_ = intermission::Resume();
            if (run_movie(out)) {
                pass_due = true; // a movie that ends at once (a board without one) is followed by the next pass as well
                main_loop::main_pass(ram_, tables_, reads, out);
            }
        }
        ran_pass = true;
    }
    if (ran_pass) {
        hardware_.end_pass(out, ram_, tables_);
    }
    apply(out);
    audio_.clear_hq();
    const std::size_t produced = audio_.render_frame(out, samples, capacity);

    TimedWrite events[kMaxEvents];
    std::size_t count = 0;
    run_display_list_interrupts(events, count, kMaxEvents);
    const Memory memory{&ram_, &tables_, firmware_};
    video_.render(memory, events, count, frame_, layers_on_ ? &layers_ : nullptr);
    ++frames_;
    return produced;
}

} // namespace pm::hw
