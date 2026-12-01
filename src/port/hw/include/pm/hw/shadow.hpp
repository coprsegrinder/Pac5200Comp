#pragma once
// The timing shadow (Step 56, user decision for exact RANDOM): a small, cycle-exact model of the 5200's processor side
// that RUNS THE ORIGINAL PROGRAM (the user's cartridge image and console firmware) from a given state, only to find out
// at which machine cycle it does what: when its pass starts, when it reads RANDOM, when the display-list interrupts and
// the vertical blank run. The C++ core still makes the game (RAM, registers, sound, picture); the shadow makes the
// time.
//
// Modelled: the 6502 with its bus cycles (`cpu6502.hpp`), the 16 KB of RAM, the cartridge and firmware, ANTIC's DMA
// that halts the processor (the display list, the screen and character fetches, player/missile DMA, memory refresh;
// patterns measured with Altirra, `dma_patterns.inc`), the non-maskable interrupts of the vertical blank and the
// display-list instructions, WSYNC, POKEY's RANDOM, the pots, the collision registers (given). Not modelled: anything
// that does not change when the processor runs.
#include <cstddef>
#include <cstdint>

#include "pm/core.hpp"
#include "pm/hw/cpu6502.hpp"
#include "pm/hw/gtia.hpp"
#include "pm/hw/pokey.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::hw {

constexpr std::uint32_t kLineCycles = 114;
constexpr std::uint32_t kFrameLines = 262;
constexpr std::uint64_t kFrameCycles = static_cast<std::uint64_t>(kLineCycles) * kFrameLines;

class ShadowObserver {
  public:
    virtual ~ShadowObserver() = default;
    // Called for each instruction: its address and the machine cycle of its first bus cycle (after any halt).
    virtual void instruction(std::uint16_t pc, std::uint64_t cycle) = 0;
    // Called for every read of RANDOM (the cycle of the bus cycle).
    virtual void random_read(std::uint64_t) {}
    // Called at every instruction boundary before the instruction (or an interrupt) starts; a scripted event may change
    // the processor here (the captures press START by entering the key handler instead of the vertical-blank handler).
    virtual void boundary(Cpu6502 &, std::uint64_t) {}
    // Checked at every instruction boundary after `boundary`: true ends the run there (before the instruction).
    virtual bool stop() const { return false; }
};

// The registers of ANTIC the processor's time depends on.
struct ShadowAntic {
    std::uint8_t dmactl = 0;
    std::uint8_t chactl = 0;
    std::uint16_t dlist = 0;
    std::uint8_t hscrol = 0;
    std::uint8_t pmbase = 0;
    std::uint8_t chbase = 0;
    std::uint8_t nmien = 0;
};

class Shadow final : public CpuBus {
  public:
    Shadow(const Tables &tables, const std::uint8_t *firmware);

    // Starts the machine at absolute cycle `cycle` (frame * 29,868 + line * 114 + cycle in line) with this state.
    void start(const Ram &ram, const Cpu6502 &cpu, const ShadowAntic &antic, std::uint64_t cycle);

    // The values the program reads from the hardware: the pots; `random_origin` is the state of POKEY's 17-bit counter
    // at absolute cycle 0. The collision registers come from the shadow's own `Gtia` (the sprite positions it is
    // written, the screen at the end of the display).
    void set_pots(const std::uint8_t pots[8]);
    void set_random_origin(std::uint32_t state) {
        random_origin_ = state;
        random_cache_valid_ = false;
    }

    // Runs instructions while the next one starts before `until`.
    void run(std::uint64_t until, ShadowObserver *observer);

    // Changes a byte of the RAM (the debugger's `e` in the captures).
    void poke(std::uint16_t address, std::uint8_t value) { ram_[address & 0x3FFF] = value; }

    std::uint64_t cycle() const { return now_; }
    const Cpu6502 &cpu() const { return cpu_; }
    const ShadowAntic &antic() const { return antic_; }
    const Ram &ram() const { return ram_state_; }
    std::uint8_t random_at(std::uint64_t cycle) const;

    // CpuBus
    std::uint8_t read(std::uint16_t address) override;
    void write(std::uint16_t address, std::uint8_t value) override;
    void dummy_read(std::uint16_t address) override;

  private:
    struct LineKind {
        std::uint8_t mode = 0; // ANTIC mode of the row (0: none)
        bool first = false;    // the first scan line of its display-list instruction (the instruction is fetched)
        bool lms = false;      // the instruction loads the memory scan counter (two more bytes)
        bool jump = false;     // a jump instruction (two address bytes)
        bool hscroll = false;
        bool dli = false; // the last line of an instruction with the interrupt bit
    };

    std::uint8_t peek(std::uint16_t address) const;
    std::uint8_t cart(std::uint16_t address) const;
    void advance();
    void begin_line(std::uint64_t line_start);
    void build_pattern(const LineKind &kind);
    void stall_for_dma_and_wsync();
    bool nmi_due() const;

    const Tables &tables_;
    const std::uint8_t *firmware_;
    Ram ram_state_{};
    std::uint8_t *ram_ = reinterpret_cast<std::uint8_t *>(&ram_state_);
    Cpu6502 cpu_;
    ShadowAntic antic_;
    std::uint64_t now_ = 0;
    std::uint64_t line_start_ = 0; // the cycle at which the current scan line started
    std::uint32_t line_ = 0;
    std::uint8_t dma_[kLineCycles] = {}; // 1: ANTIC owns this cycle of the current line
    // ANTIC's display list state
    std::uint16_t dl_pointer_ = 0;
    unsigned instruction_lines_left_ = 0;
    LineKind instruction_kind_;
    bool jvb_seen_ = false;
    // interrupts
    std::uint64_t nmi_time_ = ~std::uint64_t(0); // the cycle at which an NMI was raised and is not yet taken
    std::uint8_t nmist_ = 0x1F;
    std::uint64_t wsync_from_ = 0;
    std::uint64_t wsync_until_ = 0;
    // inputs
    std::uint8_t pots_[8] = {};
    Gtia gtia_;
    std::uint32_t random_origin_ = 1;
    mutable Pokey random_cache_;
    mutable std::uint32_t random_cache_position_ = 0;
    mutable bool random_cache_valid_ = false;
    ShadowObserver *observer_ = nullptr;
};

} // namespace pm::hw
