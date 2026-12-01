#pragma once
// A bus-cycle-exact NMOS 6502 (documented instruction set), Step 56. It exists to find out WHEN the original's code
// does what it does (the timing shadow, `shadow.hpp`): every bus cycle of every instruction goes through `CpuBus`,
// reads as `read` or, for the dummy reads of the real chip, `dummy_read`, writes as `write`, so that the system can
// halt the processor on the cycles ANTIC takes (RDY stops a 6502 only on read cycles).
#include <cstdint>

namespace pm::hw {

class CpuBus {
  public:
    virtual ~CpuBus() = default;
    virtual std::uint8_t read(std::uint16_t address) = 0;              // one bus cycle that reads (and can be halted)
    virtual void write(std::uint16_t address, std::uint8_t value) = 0; // one bus cycle that writes (cannot be halted)
    virtual void dummy_read(std::uint16_t address) = 0; // a read cycle whose value is not used (no side effect)
};

class Cpu6502 {
  public:
    std::uint8_t a = 0, x = 0, y = 0, s = 0xFF;
    std::uint16_t pc = 0;
    bool c = false, z = false, n = false, v = false, d = false, i = true;
    bool bad_opcode = false;        // an opcode outside the documented set was met (the step did nothing)
    bool no_interrupt_poll = false; // the last instruction was a taken branch to the same page: the chip does not look
                                    // for an interrupt at its end

    std::uint8_t flags(bool brk) const;
    void set_flags(std::uint8_t p);

    // Runs one instruction: its bus cycles in order.
    void step(CpuBus &bus);

    // The 7 cycles of an NMI or IRQ: PC and P pushed, the vector at `vector` (`$FFFA` or `$FFFE`) fetched; the I flag
    // set.
    void interrupt(CpuBus &bus, std::uint16_t vector);

  private:
    void push(CpuBus &bus, std::uint8_t value);
    std::uint8_t pull(CpuBus &bus);
    void set_nz(std::uint8_t value);
    void adc(std::uint8_t value);
    void sbc(std::uint8_t value);
    void compare(std::uint8_t reg, std::uint8_t value);
};

} // namespace pm::hw
