#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pixelpop::save {

// Largest save memory each system can hold. A save file bigger than its limit
// is refused rather than truncated, so a bad file never silently loses data.
namespace limits {
// NES: iNES PRG RAM and battery RAM, up to 8 KiB.
inline constexpr std::size_t NesBatteryRam = 8 * 1024;

// GBA: the largest flash chip is 128 KiB. Some cartridges append a 16-byte RTC
// footer after the flash data, which mGBA also accepts.
inline constexpr std::size_t GbaFlash = 128 * 1024;
inline constexpr std::size_t GbaRtcFooter = 16;
inline constexpr std::size_t GbaMaxSave = GbaFlash + GbaRtcFooter;
}  // namespace limits

struct FitResult {
    bool ok = false;
    std::vector<std::uint8_t> data;  // The save as it should be loaded into memory.
    std::string error;               // Set when ok is false.
};

// Checks a save file against its limit. A file shorter than chip_size is padded
// with 0xFF, the value of erased memory. A file longer than max_size is refused.
FitResult fit_save(const std::vector<std::uint8_t>& file, std::size_t chip_size,
                   std::size_t max_size);

}  // namespace pixelpop::save
