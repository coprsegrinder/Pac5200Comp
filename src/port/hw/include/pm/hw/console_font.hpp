#pragma once
// The console's character set (`$F800-$FBFF` of the 5200 firmware, 128 glyphs of 8 bytes) that the game's status line
// is drawn with (CHBASE `$F8`). The bytes are not in the source tree: the build generates `console_font.cpp` from the
// user's 5200.rom
// (`cmake/GenConsoleFont.cmake`, ADR-0010). `kConsoleFontPresent` is false when the file was not there: the font is
// then blank.
#include <cstdint>

namespace pm::hw {

extern const bool kConsoleFontPresent;
extern const std::uint8_t kConsoleFont[1024];

} // namespace pm::hw
