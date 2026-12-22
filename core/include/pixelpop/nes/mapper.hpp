#pragma once

#include "pixelpop/nes/cartridge.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pixelpop::nes {

// Cartridge hardware. A mapper decodes CPU and PPU accesses into PRG ROM, CHR
// ROM or RAM, PRG RAM, and mirroring control. The console owns the mapper.
class Mapper {
public:
    Mapper() = default;
    Mapper(const Mapper&) = delete;
    Mapper& operator=(const Mapper&) = delete;
    virtual ~Mapper() = default;

    // CPU bus. The console only forwards $6000-$FFFF here.
    virtual std::uint8_t cpu_read(std::uint16_t address) = 0;
    virtual void cpu_write(std::uint16_t address, std::uint8_t value) = 0;

    // PPU bus. The console only forwards $0000-$1FFF (pattern tables) here.
    virtual std::uint8_t ppu_read(std::uint16_t address) = 0;
    virtual void ppu_write(std::uint16_t address, std::uint8_t value) = 0;

    // Called for every PPU address-bus access, including nametable fetches.
    // MMC3 counts rising edges of PPU A12 with this. ppu_dot is the PPU's
    // running dot counter, so filters can be measured in PPU dots.
    virtual void ppu_address(std::uint16_t address, std::uint64_t ppu_dot) {
        (void)address;
        (void)ppu_dot;
    }

    // Nametable arrangement currently in effect. Mappers may change it at runtime.
    virtual Mirroring mirroring() const = 0;

    // Cartridge IRQ line (MMC3). Level-triggered until the game acknowledges it.
    virtual bool irq_asserted() const { return false; }

    // Battery-backed PRG RAM, used for save files. Empty when there is none.
    virtual std::vector<std::uint8_t>& prg_ram() = 0;

    virtual void reset() {}

    // The console sets the CPU cycle before each CPU write, so mappers that
    // depend on write timing (MMC1) can tell consecutive-cycle writes apart.
    void set_cpu_cycle(std::uint64_t cycle) { cpu_cycle_ = cycle; }

protected:
    std::uint64_t cpu_cycle_ = 0;
};

// Builds the mapper for an image. Returns nullptr and sets error for mapper
// numbers that are not implemented.
std::unique_ptr<Mapper> create_mapper(CartridgeImage image, std::string& error);

}  // namespace pixelpop::nes
