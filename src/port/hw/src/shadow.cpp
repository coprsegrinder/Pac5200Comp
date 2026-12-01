#include "pm/hw/shadow.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "pm/hw/pokey.hpp"

namespace pm::hw {

namespace {

#include "dma_patterns.inc"

// parameters of the model that Altirra's timing fixes (found by comparing the shadow's checkpoint times with Altirra's)
constexpr std::uint32_t kDliCycle =
    8; // the cycle of the last line of a display-list instruction at which ANTIC raises its NMI
constexpr std::uint32_t kVbiCycle = 8;       // the cycle of line 248 at which the vertical blank NMI is raised
constexpr std::uint32_t kNmiLead = 2;        // an NMI raised this long before an instruction ends is taken after it
constexpr std::uint32_t kWsyncRelease = 105; // WSYNC halts the processor until this cycle of the line
constexpr std::uint32_t kFirstDisplayLine = 8;
constexpr std::uint32_t kEndDisplayLine = 248;

const std::uint8_t kModeHeight[16] = {1, 1, 8, 10, 8, 16, 8, 16, 8, 4, 4, 2, 1, 2, 1, 1};

} // namespace

Shadow::Shadow(const Tables &tables, const std::uint8_t *firmware) : tables_(tables), firmware_(firmware) {}

void Shadow::start(const Ram &ram, const Cpu6502 &cpu, const ShadowAntic &antic, std::uint64_t cycle) {
    ram_state_ = ram;
    gtia_ = Gtia();
    cpu_ = cpu;
    antic_ = antic;
    now_ = cycle;
    line_start_ = cycle - cycle % kLineCycles;
    line_ = static_cast<std::uint32_t>((cycle / kLineCycles) % kFrameLines);
    nmi_time_ = ~std::uint64_t(0);
    nmist_ = 0x1F;
    wsync_until_ = 0;
    wsync_from_ = 0;
    instruction_lines_left_ = 0;
    jvb_seen_ = true; // inside the vertical blank: the display list is reloaded at line 8
    begin_line(line_start_);
}

void Shadow::set_pots(const std::uint8_t pots[8]) { std::memcpy(pots_, pots, sizeof pots_); }

std::uint8_t Shadow::cart(std::uint16_t address) const {
    const std::uint16_t offset = address & 0x1FFFu;
    return tables_.at(static_cast<std::uint16_t>(kProgramBase + (address >= 0x8000 ? 0x2000u : 0u) + offset));
}

// The reads come in the order of time: the counter goes on from the last one read (a step back or a new origin starts
// from the origin).
std::uint8_t Shadow::random_at(std::uint64_t cycle) const {
    const std::uint32_t position = static_cast<std::uint32_t>(cycle % kPolyPeriod);
    if (!random_cache_valid_ || position < random_cache_position_) {
        random_cache_ = Pokey(random_origin_);
        random_cache_position_ = 0;
        random_cache_valid_ = true;
    }
    random_cache_.advance(position - random_cache_position_);
    random_cache_position_ = position;
    return random_cache_.random();
}

std::uint8_t Shadow::peek(std::uint16_t address) const {
    if (address < 0x4000) {
        return ram_[address];
    }
    if (address < 0xC000) {
        return cart(address);
    }
    if (address >= 0xF800) {
        return firmware_ != nullptr ? firmware_[address - 0xF800] : 0;
    }
    if (address >= 0xC000 && address < 0xD000) { // GTIA
        switch (address & 0x1F) {
        case 0x02:
            return gtia_.m2pf();
        case 0x09:
            return gtia_.m1pl();
        case 0x0A:
            return gtia_.m2pl();
        default:
            return 0;
        }
    }
    if (address >= 0xD400 && address < 0xD500) { // ANTIC
        switch (address & 0xF) {
        case 0x0B:
            return static_cast<std::uint8_t>(line_ >> 1);
        case 0x0F:
            return nmist_;
        default:
            return 0xFF;
        }
    }
    if (address >= 0xE800 && address < 0xEC00) { // POKEY
        const unsigned reg = address & 0xFu;
        if (reg < 8) {
            return pots_[reg];
        }
        if (reg == 0x0A) {
            return random_at(now_);
        }
        if (reg == 0x09) {
            return 0xFF; // KBCODE
        }
        return 0xFF;
    }
    return 0;
}

void Shadow::build_pattern(const LineKind &kind) {
    std::memset(dma_, 0, sizeof dma_);
    const bool display = line_ >= kFirstDisplayLine && line_ < kEndDisplayLine;
    if (display && (antic_.dmactl & 0x04) != 0) {
        dma_[0] = 1; // missile
    }
    if (display && (antic_.dmactl & 0x08) != 0) {
        for (unsigned k = 2; k < 6; ++k) {
            dma_[k] = 1; // players
        }
    }
    if (kind.first || kind.jump) {
        dma_[1] = 1; // display list instruction
    }
    if (kind.lms || kind.jump) {
        dma_[6] = dma_[7] = 1; // its address
    }
    const bool wide = kind.hscroll && kind.mode >= 2 && (antic_.dmactl & 3) != 0 && kind.mode != 6 && kind.mode != 7;
    if (!wide) {
        for (unsigned k = 0; k < 9; ++k) {
            dma_[25 + 4 * k] = 1; // memory refresh
        }
    }
    if (kind.mode >= 2 && (antic_.dmactl & 3) != 0) {
        const char *fetch = nullptr;
        if (kind.mode == 6 || kind.mode == 7) {
            fetch = kind.first ? kFetch20First : kFetch20Next;
        } else if (wide) {
            fetch =
                (kind.first ? (kind.lms ? kFetchWideFirst : kFetchWideFirstNoLms) : kFetchWideNext)[antic_.hscrol & 15];
        } else {
            fetch = kind.first ? kFetch40First : kFetch40Next;
        }
        // (in a row with fine scrolling the table also holds the refresh cycles, at the cycles the processor stops at)
        for (unsigned k = 0; k < kLineCycles; ++k) {
            if (fetch[k] == '*') {
                dma_[k] = 1;
            }
        }
    }
}

void Shadow::begin_line(std::uint64_t line_start) {
    LineKind kind;
    if (line_ == kFirstDisplayLine - 1 || line_ == 0) {
        jvb_seen_ = false;
    }
    if (line_ == kFirstDisplayLine) {
        dl_pointer_ = antic_.dlist;
        instruction_lines_left_ = 0;
        jvb_seen_ = false;
    }
    if (line_ >= kFirstDisplayLine && line_ < kEndDisplayLine && (antic_.dmactl & 0x20) != 0 && !jvb_seen_) {
        if (instruction_lines_left_ == 0) {
            const std::uint8_t instruction = peek(dl_pointer_);
            dl_pointer_ = static_cast<std::uint16_t>(dl_pointer_ + 1);
            const unsigned mode = instruction & 0x0Fu;
            instruction_kind_ = LineKind();
            instruction_kind_.mode = static_cast<std::uint8_t>(mode);
            instruction_kind_.dli = (instruction & 0x80) != 0;
            if (mode == 0) {
                instruction_lines_left_ = ((instruction >> 4) & 7u) + 1u;
            } else if (mode == 1) {
                const std::uint16_t target = static_cast<std::uint16_t>(
                    peek(dl_pointer_) | peek(static_cast<std::uint16_t>(dl_pointer_ + 1)) << 8);
                dl_pointer_ = static_cast<std::uint16_t>(dl_pointer_ + 2);
                instruction_kind_.jump = true;
                instruction_lines_left_ = 1;
                if ((instruction & 0x40) != 0) {
                    jvb_seen_ = true;
                } else {
                    dl_pointer_ = target;
                }
            } else {
                instruction_kind_.lms = (instruction & 0x40) != 0;
                instruction_kind_.hscroll = (instruction & 0x10) != 0;
                if (instruction_kind_.lms) {
                    dl_pointer_ = static_cast<std::uint16_t>(dl_pointer_ + 2);
                }
                instruction_lines_left_ = kModeHeight[mode];
            }
            instruction_kind_.first = true;
            kind = instruction_kind_;
            kind.dli = false;
            if (instruction_lines_left_ == 1) {
                kind.dli = instruction_kind_.dli;
            }
            --instruction_lines_left_;
        } else {
            kind = instruction_kind_;
            kind.first = false;
            kind.lms = false;
            kind.jump = false;
            kind.dli = instruction_kind_.dli && instruction_lines_left_ == 1;
            --instruction_lines_left_;
        }
    }
    build_pattern(kind);
    if (kind.dli && (antic_.nmien & 0x80) != 0) {
        nmi_time_ = line_start + kDliCycle;
        nmist_ = static_cast<std::uint8_t>((nmist_ & 0x1F) | 0x80);
    }
    if (line_ == kEndDisplayLine) {
        gtia_.display(ram_state_,
                      tables_); // the frame just displayed: the collisions of its sprites with the playfield
    }
    if (line_ == kEndDisplayLine && (antic_.nmien & 0x40) != 0) {
        nmi_time_ = line_start + kVbiCycle;
        nmist_ = static_cast<std::uint8_t>((nmist_ & 0x1F) | 0x40);
    }
}

void Shadow::advance() {
    ++now_;
    if (now_ - line_start_ >= kLineCycles) {
        line_start_ += kLineCycles;
        line_ = (line_ + 1) % kFrameLines;
        begin_line(line_start_);
    }
}

void Shadow::stall_for_dma_and_wsync() {
    while (dma_[now_ - line_start_] != 0 || (now_ >= wsync_from_ && now_ < wsync_until_)) {
        advance();
    }
}

std::uint8_t Shadow::read(std::uint16_t address) {
    stall_for_dma_and_wsync();
    if (address == 0xE80A && observer_ != nullptr) {
        observer_->random_read(now_);
    }
    const std::uint8_t value = peek(address);
    advance();
    return value;
}

void Shadow::dummy_read(std::uint16_t) {
    stall_for_dma_and_wsync();
    advance();
}

void Shadow::write(std::uint16_t address, std::uint8_t value) {
    stall_for_dma_and_wsync(); // the 5200's processor (SALLY) is halted on any bus cycle, not only on reads
    if (address < 0x4000) {
        ram_[address] = value;
    } else if (address >= 0xC000 && address < 0xD000) {
        gtia_.write(static_cast<std::uint16_t>(0xC000 + (address & 0x1F)), value); // HPOSP/M, HITCLR
    } else if (address >= 0xD400 && address < 0xD500) {
        switch (address & 0xF) {
        case 0x07:
            antic_.pmbase = value;
            gtia_.write(0xD407, value);
            break;
        case 0x00:
            antic_.dmactl = value;
            break;
        case 0x01:
            antic_.chactl = value;
            break;
        case 0x02:
            antic_.dlist = static_cast<std::uint16_t>((antic_.dlist & 0xFF00) | value);
            break;
        case 0x03:
            antic_.dlist = static_cast<std::uint16_t>((antic_.dlist & 0x00FF) | value << 8);
            break;
        case 0x04:
            antic_.hscrol = value;
            break;
        case 0x09:
            antic_.chbase = value;
            break;
        case 0x0A: // WSYNC: the processor is halted until the end of the line
            // the halt begins one cycle after the write cycle (the next cycle still runs) and ends at the same cycle of
            // the line
            wsync_from_ = now_ + 2;
            wsync_until_ =
                line_start_ + (now_ - line_start_ < kWsyncRelease ? kWsyncRelease : kLineCycles + kWsyncRelease);
            break;
        case 0x0E:
            antic_.nmien = value;
            break;
        case 0x0F: // NMIRES
            nmist_ = 0x1F;
            break;
        default:
            break;
        }
    }
    advance();
}

// An NMI raised at least `kNmiLead` cycles before an instruction ends is taken after it; a taken branch to the same
// page polls one cycle earlier (the chip does not look in its last cycle).
bool Shadow::nmi_due() const {
    return nmi_time_ != ~std::uint64_t(0) && nmi_time_ + kNmiLead + (cpu_.no_interrupt_poll ? 1u : 0u) <= now_;
}

void Shadow::run(std::uint64_t until, ShadowObserver *observer) {
    observer_ = observer;
    while (now_ < until) {
        // At an instruction boundary the debugger sees the address whether the instruction runs or an NMI is taken
        // instead; the time is that of the first cycle after any halt
        if (observer != nullptr) {
            observer->boundary(cpu_, now_);
            if (observer->stop()) {
                break;
            }
        }
        const bool nmi = nmi_due();
        if (observer != nullptr) {
            std::uint64_t t = now_;
            while (t - line_start_ < kLineCycles &&
                   (dma_[t - line_start_] != 0 || (t >= wsync_from_ && t < wsync_until_))) {
                ++t;
            }
            observer->instruction(cpu_.pc, t);
        }
        if (nmi) {
            nmi_time_ = ~std::uint64_t(0);
            cpu_.interrupt(*this, 0xFFFA);
        } else {
            cpu_.step(*this);
        }
    }
    observer_ = nullptr;
}

} // namespace pm::hw
