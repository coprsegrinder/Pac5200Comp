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

bool is_video_register(std::uint16_t address) {
    return (address >= 0xC000 && address < 0xC020) || (address >= 0xD400 && address < 0xD410);
}

} // namespace

Machine::Machine(const Tables &tables, const std::uint8_t *firmware, const Pokey &random_start)
    : random_start_(random_start), tables_(tables), firmware_(firmware), hardware_(random_start) {
    if (firmware_ == nullptr) {
        std::memcpy(font_, kConsoleFont, sizeof kConsoleFont);
        firmware_ = font_;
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

void Machine::power_on(const Ram &entry) {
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
    if (low == 0) {
        ram_at(ram_, kRtclokHigh) = static_cast<std::uint8_t>(ram_at(ram_, kRtclokHigh) + 1);
    }
    for (unsigned i = 0; i < 8; ++i) {
        ram_at(ram_, static_cast<std::uint16_t>(kPots + i)) = input.pots[i];
    }
}

void Machine::firmware_shadows() {
    video_.write(0xD402, ram_at(ram_, kShadowDlist));
    video_.write(0xD403, ram_at(ram_, kShadowDlist + 1));
    video_.write(0xD400, ram_at(ram_, kShadowDmactl));
    for (unsigned k = 0; k < 4; ++k) {
        video_.write(static_cast<std::uint16_t>(0xC012 + k),
                     ram_at(ram_, static_cast<std::uint16_t>(kShadowColours + k))); // players
        video_.write(static_cast<std::uint16_t>(0xC016 + k),
                     ram_at(ram_, static_cast<std::uint16_t>(kShadowColours + 4 + k)));
    }
    video_.write(0xC01A, ram_at(ram_, static_cast<std::uint16_t>(kShadowColours + 8)));
}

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
        }
        in_intermission_ = false;
        movie_ = intermission::Resume();
        run_start_game(out);
    } else {
        if (ram_at(ram_, kCritic) == 0) {
            firmware_shadows();
            interrupts::vertical_blank(ram_, out);
        }
        const HardwareReads reads = hardware_.reads();
        // The main loop starts a pass whenever FrameWait is clear. The vertical blank clears it; a pass re-arms it at
        // its start. A pass that ends inside the frame it began in therefore waits for the next vertical blank, but the
        // end of an intermission (whose last wait returned at the vertical blank) leaves it clear: the next pass
        // follows at once, in the same frame (F-402).
        bool pass_due = !in_intermission_;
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
    const std::size_t produced = audio_.render_frame(out, samples, capacity);

    TimedWrite events[kMaxEvents];
    std::size_t count = 0;
    run_display_list_interrupts(events, count, kMaxEvents);
    const Memory memory{&ram_, &tables_, firmware_};
    video_.render(memory, events, count, frame_);
    ++frames_;
    return produced;
}

} // namespace pm::hw
