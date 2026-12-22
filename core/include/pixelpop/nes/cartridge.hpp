#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pixelpop::nes {

enum class Mirroring : std::uint8_t {
    Horizontal,
    Vertical,
    SingleScreenLow,
    SingleScreenHigh,
    FourScreen,
};

// A parsed iNES image: header fields plus the PRG and CHR data.
struct CartridgeImage {
    std::uint8_t mapper_id = 0;
    Mirroring mirroring = Mirroring::Horizontal;
    bool battery_backed = false;
    std::vector<std::uint8_t> prg_rom;
    std::vector<std::uint8_t> chr_rom;   // Empty when the cartridge uses CHR RAM.
    std::size_t chr_ram_size = 0;        // Bytes of CHR RAM when chr_rom is empty.
    std::size_t prg_ram_size = 0;        // Bytes of PRG RAM at $6000-$7FFF.
};

// Parses an iNES file (also accepts the NES 2.0 base header). Returns false and
// sets error on failure.
bool parse_ines(const std::vector<std::uint8_t>& file, CartridgeImage& out, std::string& error);

}  // namespace pixelpop::nes
