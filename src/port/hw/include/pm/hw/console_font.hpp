#pragma once
// The console's firmware (`$F800-$FFFF`, 2 KB): the character set the game's status line is drawn with (`$F800-$FBFF`,
// 128 glyphs of 8 bytes, CHBASE `$F8`) and the interrupt code the timing shadow runs (`shadow.hpp`). The bytes are not
// in the source tree: the build generates `console_font.cpp` from the user's 5200.rom (`cmake/GenConsoleFont.cmake`,
// ADR-0010). `kConsoleFirmwarePresent` is false when the file was not there: the font is then blank and the shadow
// cannot run.
#include <cstdint>

namespace pm::hw {

extern const bool kConsoleFirmwarePresent;
extern const std::uint8_t kConsoleFirmware[2048];

} // namespace pm::hw
