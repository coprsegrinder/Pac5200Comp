#include "pm/hw/cpu6502.hpp"

namespace pm::hw {

namespace {

struct OpInfo {
    std::uint8_t mnemonic;
    std::uint8_t mode;
};

#include "cpu_table.inc"

enum Mode : std::uint8_t { kImp, kAcc, kImm, kZp, kZpx, kZpy, kAbs, kAbx, kAby, kInd, kIzx, kIzy, kRel };
enum Access : std::uint8_t { kRead, kWrite, kModify };

std::uint16_t word(std::uint8_t lo, std::uint8_t hi) { return static_cast<std::uint16_t>(lo | hi << 8); }

} // namespace

std::uint8_t Cpu6502::flags(bool brk) const {
    return static_cast<std::uint8_t>((c ? 1 : 0) | (z ? 2 : 0) | (i ? 4 : 0) | (d ? 8 : 0) | (brk ? 0x10 : 0) | 0x20 |
                                     (v ? 0x40 : 0) | (n ? 0x80 : 0));
}

void Cpu6502::set_flags(std::uint8_t p) {
    c = (p & 1) != 0;
    z = (p & 2) != 0;
    i = (p & 4) != 0;
    d = (p & 8) != 0;
    v = (p & 0x40) != 0;
    n = (p & 0x80) != 0;
}

void Cpu6502::push(CpuBus &bus, std::uint8_t value) {
    bus.write(static_cast<std::uint16_t>(0x100 + s), value);
    s = static_cast<std::uint8_t>(s - 1);
}

std::uint8_t Cpu6502::pull(CpuBus &bus) {
    s = static_cast<std::uint8_t>(s + 1);
    return bus.read(static_cast<std::uint16_t>(0x100 + s));
}

void Cpu6502::set_nz(std::uint8_t value) {
    z = value == 0;
    n = (value & 0x80) != 0;
}

void Cpu6502::adc(std::uint8_t value) {
    if (d) {
        unsigned lo = (a & 0xFu) + (value & 0xFu) + (c ? 1u : 0u);
        unsigned hi = (a >> 4) + (value >> 4);
        z = ((a + value + (c ? 1u : 0u)) & 0xFF) == 0;
        if (lo > 9) {
            lo += 6;
            hi += lo > 0xF ? 1u : 0u;
        }
        lo &= 0xF;
        n = (hi & 8) != 0;
        v = ((~(a ^ value) & (a ^ (hi << 4))) & 0x80) != 0;
        if (hi > 9) {
            hi += 6;
        }
        c = hi > 0xF;
        a = static_cast<std::uint8_t>(((hi & 0xF) << 4) | lo);
    } else {
        const unsigned t = a + value + (c ? 1u : 0u);
        v = ((~(a ^ value) & (a ^ t)) & 0x80) != 0;
        c = t > 0xFF;
        a = static_cast<std::uint8_t>(t);
        set_nz(a);
    }
}

void Cpu6502::sbc(std::uint8_t value) {
    const int t = static_cast<int>(a) - value - (c ? 0 : 1);
    if (d) {
        int lo = (a & 0xF) - (value & 0xF) - (c ? 0 : 1);
        int hi = (a >> 4) - (value >> 4);
        if (lo < 0) {
            lo -= 6;
            --hi;
        }
        if (hi < 0) {
            hi -= 6;
        }
        v = ((a ^ value) & (a ^ (t & 0xFF)) & 0x80) != 0;
        c = t >= 0;
        set_nz(static_cast<std::uint8_t>(t));
        a = static_cast<std::uint8_t>(((hi & 0xF) << 4) | (lo & 0xF));
    } else {
        v = ((a ^ value) & (a ^ t) & 0x80) != 0;
        c = t >= 0;
        a = static_cast<std::uint8_t>(t);
        set_nz(a);
    }
}

void Cpu6502::compare(std::uint8_t reg, std::uint8_t value) {
    c = reg >= value;
    set_nz(static_cast<std::uint8_t>(reg - value));
}

void Cpu6502::interrupt(CpuBus &bus, std::uint16_t vector) {
    bus.dummy_read(pc);
    bus.dummy_read(pc);
    push(bus, static_cast<std::uint8_t>(pc >> 8));
    push(bus, static_cast<std::uint8_t>(pc));
    push(bus, flags(false));
    i = true;
    const std::uint8_t lo = bus.read(vector);
    const std::uint8_t hi = bus.read(static_cast<std::uint16_t>(vector + 1));
    pc = word(lo, hi);
}

void Cpu6502::step(CpuBus &bus) {
    no_interrupt_poll = false;
    const std::uint8_t opcode = bus.read(pc);
    pc = static_cast<std::uint16_t>(pc + 1);
    const OpInfo info = kOps[opcode];
    if (info.mnemonic == 255) {
        bad_opcode = true;
        return;
    }
    const Mode mode = static_cast<Mode>(info.mode);
    const auto fetch = [&]() {
        const std::uint8_t b = bus.read(pc);
        pc = static_cast<std::uint16_t>(pc + 1);
        return b;
    };
    if (info.mnemonic == kJsr) { // fetch, fetch, stack dummy read, two pushes, fetch
        const std::uint8_t lo = fetch();
        bus.dummy_read(static_cast<std::uint16_t>(0x100 + s));
        push(bus, static_cast<std::uint8_t>(pc >> 8));
        push(bus, static_cast<std::uint8_t>(pc));
        pc = word(lo, bus.read(pc));
        return;
    }
    Access access = kRead; // the kind of memory access the instruction makes
    switch (info.mnemonic) {
    case kSta:
    case kStx:
    case kSty:
        access = kWrite;
        break;
    case kAsl:
    case kLsr:
    case kRol:
    case kRor:
    case kDec:
    case kInc:
        access = kModify;
        break;
    default:
        break;
    }
    std::uint16_t ea = 0;
    switch (mode) {
    case kImp:
    case kAcc:
        bus.dummy_read(pc);
        break;
    case kImm:
        ea = pc;
        pc = static_cast<std::uint16_t>(pc + 1);
        break;
    case kZp:
        ea = fetch();
        break;
    case kZpx:
    case kZpy: {
        const std::uint8_t base = fetch();
        bus.dummy_read(base);
        ea = static_cast<std::uint8_t>(base + (mode == kZpx ? x : y));
        break;
    }
    case kAbs: {
        const std::uint8_t lo = fetch();
        ea = word(lo, fetch());
        break;
    }
    case kAbx:
    case kAby: {
        const std::uint8_t lo = fetch();
        const std::uint16_t base = word(lo, fetch());
        ea = static_cast<std::uint16_t>(base + (mode == kAbx ? x : y));
        if (access != kRead || (ea & 0xFF00) != (base & 0xFF00)) {
            bus.dummy_read(static_cast<std::uint16_t>((base & 0xFF00) | (ea & 0xFF)));
        }
        break;
    }
    case kIzx: {
        const std::uint8_t zp = fetch();
        bus.dummy_read(zp);
        const std::uint8_t p = static_cast<std::uint8_t>(zp + x);
        const std::uint8_t lo = bus.read(p);
        ea = word(lo, bus.read(static_cast<std::uint8_t>(p + 1)));
        break;
    }
    case kIzy: {
        const std::uint8_t zp = fetch();
        const std::uint8_t lo = bus.read(zp);
        const std::uint16_t base = word(lo, bus.read(static_cast<std::uint8_t>(zp + 1)));
        ea = static_cast<std::uint16_t>(base + y);
        if (access != kRead || (ea & 0xFF00) != (base & 0xFF00)) {
            bus.dummy_read(static_cast<std::uint16_t>((base & 0xFF00) | (ea & 0xFF)));
        }
        break;
    }
    case kInd: { // JMP (indirect), with the original chip's page-wrap of the pointer
        const std::uint8_t lo = fetch();
        const std::uint16_t pointer = word(lo, fetch());
        const std::uint8_t target_lo = bus.read(pointer);
        const std::uint8_t target_hi =
            bus.read(static_cast<std::uint16_t>((pointer & 0xFF00) | ((pointer + 1) & 0xFF)));
        pc = word(target_lo, target_hi);
        return;
    }
    case kRel: {
        const std::uint8_t offset = fetch();
        bool take = false;
        switch (info.mnemonic) {
        case kBcc:
            take = !c;
            break;
        case kBcs:
            take = c;
            break;
        case kBeq:
            take = z;
            break;
        case kBne:
            take = !z;
            break;
        case kBmi:
            take = n;
            break;
        case kBpl:
            take = !n;
            break;
        case kBvc:
            take = !v;
            break;
        default:
            take = v; // BVS
            break;
        }
        if (take) {
            const std::uint16_t target = static_cast<std::uint16_t>(pc + static_cast<std::int8_t>(offset));
            bus.dummy_read(pc);
            if ((target & 0xFF00) != (pc & 0xFF00)) {
                bus.dummy_read(static_cast<std::uint16_t>((pc & 0xFF00) | (target & 0xFF)));
            } else {
                no_interrupt_poll = true;
            }
            pc = target;
        }
        return;
    }
    }
    const auto load = [&]() { return bus.read(ea); };
    switch (info.mnemonic) {
    case kLda:
        a = load();
        set_nz(a);
        break;
    case kLdx:
        x = load();
        set_nz(x);
        break;
    case kLdy:
        y = load();
        set_nz(y);
        break;
    case kSta:
        bus.write(ea, a);
        break;
    case kStx:
        bus.write(ea, x);
        break;
    case kSty:
        bus.write(ea, y);
        break;
    case kAdc:
        adc(load());
        break;
    case kSbc:
        sbc(load());
        break;
    case kAnd:
        a = static_cast<std::uint8_t>(a & load());
        set_nz(a);
        break;
    case kOra:
        a = static_cast<std::uint8_t>(a | load());
        set_nz(a);
        break;
    case kEor:
        a = static_cast<std::uint8_t>(a ^ load());
        set_nz(a);
        break;
    case kCmp:
        compare(a, load());
        break;
    case kCpx:
        compare(x, load());
        break;
    case kCpy:
        compare(y, load());
        break;
    case kBit: {
        const std::uint8_t m = load();
        z = (a & m) == 0;
        n = (m & 0x80) != 0;
        v = (m & 0x40) != 0;
        break;
    }
    case kAsl:
    case kLsr:
    case kRol:
    case kRor:
    case kInc:
    case kDec: {
        std::uint8_t m = mode == kAcc ? a : load();
        if (mode != kAcc) {
            bus.write(ea, m); // the processor writes the old value back before the new one
        }
        switch (info.mnemonic) {
        case kAsl:
            c = (m & 0x80) != 0;
            m = static_cast<std::uint8_t>(m << 1);
            break;
        case kLsr:
            c = (m & 1) != 0;
            m = static_cast<std::uint8_t>(m >> 1);
            break;
        case kRol: {
            const bool carry = c;
            c = (m & 0x80) != 0;
            m = static_cast<std::uint8_t>((m << 1) | (carry ? 1 : 0));
            break;
        }
        case kRor: {
            const bool carry = c;
            c = (m & 1) != 0;
            m = static_cast<std::uint8_t>((m >> 1) | (carry ? 0x80 : 0));
            break;
        }
        case kInc:
            m = static_cast<std::uint8_t>(m + 1);
            break;
        default:
            m = static_cast<std::uint8_t>(m - 1);
            break;
        }
        set_nz(m);
        if (mode == kAcc) {
            a = m;
        } else {
            bus.write(ea, m);
        }
        break;
    }
    case kInx:
        x = static_cast<std::uint8_t>(x + 1);
        set_nz(x);
        break;
    case kIny:
        y = static_cast<std::uint8_t>(y + 1);
        set_nz(y);
        break;
    case kDex:
        x = static_cast<std::uint8_t>(x - 1);
        set_nz(x);
        break;
    case kDey:
        y = static_cast<std::uint8_t>(y - 1);
        set_nz(y);
        break;
    case kTax:
        x = a;
        set_nz(x);
        break;
    case kTay:
        y = a;
        set_nz(y);
        break;
    case kTxa:
        a = x;
        set_nz(a);
        break;
    case kTya:
        a = y;
        set_nz(a);
        break;
    case kTsx:
        x = s;
        set_nz(x);
        break;
    case kTxs:
        s = x;
        break;
    case kClc:
        c = false;
        break;
    case kSec:
        c = true;
        break;
    case kCld:
        d = false;
        break;
    case kSed:
        d = true;
        break;
    case kCli:
        i = false;
        break;
    case kSei:
        i = true;
        break;
    case kClv:
        v = false;
        break;
    case kNop:
        break;
    case kPha:
        push(bus, a);
        break;
    case kPhp:
        push(bus, flags(true));
        break;
    case kPla:
        bus.dummy_read(static_cast<std::uint16_t>(0x100 + s));
        a = pull(bus);
        set_nz(a);
        break;
    case kPlp:
        bus.dummy_read(static_cast<std::uint16_t>(0x100 + s));
        set_flags(pull(bus));
        break;
    case kJmp:
        pc = ea;
        break;
    case kRts: {
        bus.dummy_read(static_cast<std::uint16_t>(0x100 + s));
        const std::uint8_t lo = pull(bus);
        const std::uint8_t hi = pull(bus);
        pc = static_cast<std::uint16_t>(word(lo, hi) + 1);
        bus.dummy_read(pc);
        break;
    }
    case kRti: {
        bus.dummy_read(static_cast<std::uint16_t>(0x100 + s));
        set_flags(pull(bus));
        const std::uint8_t lo = pull(bus);
        const std::uint8_t hi = pull(bus);
        pc = word(lo, hi);
        break;
    }
    default: // BRK
        bad_opcode = true;
        break;
    }
}

} // namespace pm::hw
