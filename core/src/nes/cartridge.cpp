#include "pixelpop/nes/cartridge.hpp"

namespace pixelpop::nes {

namespace {

constexpr std::size_t HeaderSize = 16;
constexpr std::size_t TrainerSize = 512;
constexpr std::size_t PrgBankSize = 16 * 1024;
constexpr std::size_t ChrBankSize = 8 * 1024;

}  // namespace

bool parse_ines(const std::vector<std::uint8_t>& file, CartridgeImage& out, std::string& error) {
    if (file.size() < HeaderSize || file[0] != 'N' || file[1] != 'E' || file[2] != 'S' || file[3] != 0x1A) {
        error = "not an iNES file (missing NES<EOF> signature)";
        return false;
    }

    const std::uint8_t flags6 = file[6];
    const std::uint8_t flags7 = file[7];
    const bool nes2 = (flags7 & 0x0C) == 0x08;

    // NES 2.0 can extend the mapper number and the bank counts. Only the
    // low 8 bits of the mapper are kept, which is enough for the mappers here.
    if (nes2 && (file[8] & 0x0F) != 0) {
        error = "NES 2.0 mapper numbers above 255 are not supported";
        return false;
    }
    const std::size_t prg_banks = file[4];
    const std::size_t chr_banks = file[5];
    if (prg_banks == 0) {
        error = "iNES file has no PRG ROM";
        return false;
    }

    out = CartridgeImage{};
    out.mapper_id = static_cast<std::uint8_t>((flags6 >> 4) | (flags7 & 0xF0));
    out.battery_backed = (flags6 & 0x02) != 0;
    if (flags6 & 0x08) {
        out.mirroring = Mirroring::FourScreen;
    } else if (flags6 & 0x01) {
        out.mirroring = Mirroring::Vertical;
    } else {
        out.mirroring = Mirroring::Horizontal;
    }

    // Header byte 8 counts 8 KiB units of PRG RAM. iNES 1.0 files that leave
    // it at zero get 8 KiB for compatibility, as most emulators do. Test ROMs
    // report through $6000 without a battery, so this is needed.
    const std::size_t prg_ram_units = file[8] != 0 ? file[8] : 1;
    out.prg_ram_size = prg_ram_units * 8 * 1024;

    const std::size_t trainer = (flags6 & 0x04) ? TrainerSize : 0;
    const std::size_t prg_offset = HeaderSize + trainer;
    const std::size_t prg_size = prg_banks * PrgBankSize;
    const std::size_t chr_offset = prg_offset + prg_size;
    const std::size_t chr_size = chr_banks * ChrBankSize;
    if (file.size() < chr_offset + chr_size) {
        error = "iNES file is truncated";
        return false;
    }

    out.prg_rom.assign(file.begin() + static_cast<std::ptrdiff_t>(prg_offset),
                       file.begin() + static_cast<std::ptrdiff_t>(prg_offset + prg_size));
    if (chr_banks > 0) {
        out.chr_rom.assign(file.begin() + static_cast<std::ptrdiff_t>(chr_offset),
                           file.begin() + static_cast<std::ptrdiff_t>(chr_offset + chr_size));
    } else {
        out.chr_ram_size = ChrBankSize;
    }
    return true;
}

}  // namespace pixelpop::nes
