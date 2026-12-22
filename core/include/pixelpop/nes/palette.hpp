#pragma once

#include <array>
#include <cstdint>

namespace pixelpop::nes {

// NTSC 2C02 colours as 0xRRGGBB, indexed by the 6-bit colour number ($00-$3F).
extern const std::array<std::uint32_t, 64> kNesPalette;

}  // namespace pixelpop::nes
