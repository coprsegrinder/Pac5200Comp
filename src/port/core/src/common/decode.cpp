#include "pm/common/decode.hpp"

namespace pm::common {

std::size_t decode_a(const Tables &t, std::uint16_t start, std::uint8_t *out, std::size_t capacity,
                     std::uint16_t *end) {
    std::size_t n = 0;
    std::uint16_t p = start;
    for (;;) {
        const std::uint8_t b = t.at(p);
        if (b == 0xFF) {
            if (end != nullptr) {
                *end = p;
            }
            return n;
        }
        std::uint8_t pieces[3];
        std::size_t count = 0;
        std::size_t repeat = 1;
        if (b < 0x80) {
            pieces[count++] = b;
            p = static_cast<std::uint16_t>(p + 1);
        } else if (b < 0xC0) {
            pieces[count++] = t.at(static_cast<std::uint16_t>(p + 1));
            repeat = static_cast<std::size_t>(b & 0x3F) + 1;
            p = static_cast<std::uint16_t>(p + 2);
        } else {
            const std::uint8_t next = t.at(static_cast<std::uint16_t>(p + 1));
            pieces[count++] = static_cast<std::uint8_t>(b & 0x3F);
            pieces[count++] = static_cast<std::uint8_t>(next >> 4);
            pieces[count++] = static_cast<std::uint8_t>(next & 0x0F);
            p = static_cast<std::uint16_t>(p + 2);
        }
        for (std::size_t r = 0; r < repeat; ++r) {
            for (std::size_t i = 0; i < count; ++i) {
                if (n >= capacity) {
                    return capacity + 1;
                }
                out[n++] = pieces[i];
            }
        }
    }
}

std::size_t decode_b(const Tables &t, std::uint16_t start, std::uint8_t *out, std::size_t capacity,
                     std::uint16_t *end) {
    std::size_t n = 0;
    std::uint16_t p = start;
    for (;;) {
        const std::uint8_t b = t.at(p);
        p = static_cast<std::uint16_t>(p + 1);
        if (b == 0xFF) {
            if (end != nullptr) {
                *end = static_cast<std::uint16_t>(p - 1);
            }
            return n;
        }
        const std::uint8_t value = t.at(table_address(table::kDictionary, b & 0x3Fu));
        const std::size_t repeat = b < 0x40 ? 1 : static_cast<std::size_t>(b >> 6) + 1;
        for (std::size_t r = 0; r < repeat; ++r) {
            if (n >= capacity) {
                return capacity + 1;
            }
            out[n++] = value;
        }
    }
}

} // namespace pm::common
