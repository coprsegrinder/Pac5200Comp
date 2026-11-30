#pragma once
// Module `common`: the two stream decoders of the start-up (F-084), reading the compressed streams from the user's ROM.
#include <cstddef>
#include <cstdint>

#include "pm/tables.hpp"

namespace pm::common {

// Decoder A (`$842A`): a byte below `$80` is a literal; `$80-$BF` is (b & $3F) + 1 copies of the next byte; `$C0-$FE`
// outputs b & $3F then the high and the low nibble of the next byte; `$FF` ends. Returns the bytes written, or
// `capacity + 1` on overflow.
std::size_t decode_a(const Tables &t, std::uint16_t start, std::uint8_t *out, std::size_t capacity,
                     std::uint16_t *end = nullptr);

// Decoder B (`$86CC`): a byte below `$40` outputs dictionary entry b; `$40-$FE` outputs entry (b & $3F) exactly (b >>
// 6) + 1 times;
// `$FF` ends. The dictionary is the 64 bytes at `table::kDictionary`. Returns the bytes written, or `capacity + 1` on
// overflow.
std::size_t decode_b(const Tables &t, std::uint16_t start, std::uint8_t *out, std::size_t capacity,
                     std::uint16_t *end = nullptr);

} // namespace pm::common
