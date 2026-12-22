#include "pixelpop/nes/mapper.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pixelpop::nes {
namespace {

constexpr std::size_t kPrg8K = 0x2000;
constexpr std::size_t kPrg16K = 0x4000;
constexpr std::size_t kChr1K = 0x0400;
constexpr std::size_t kChr4K = 0x1000;
constexpr std::size_t kChr8K = 0x2000;
constexpr std::uint16_t kPrgRamBase = 0x6000;
constexpr std::size_t kNoIndex = static_cast<std::size_t>(-1);

// MMC3 ignores A12 rising edges unless A12 was low for at least this many PPU dots.
constexpr std::uint64_t kA12FilterDots = 9;

// Byte index for a bank-switched window. Banks wrap modulo the bank count, so a
// ROM smaller than its window mirrors itself across the window.
std::size_t banked_index(std::size_t size, std::size_t bank, std::size_t bank_size,
                         std::uint16_t address) {
    const std::size_t banks = size / bank_size;
    if (banks == 0) {
        return kNoIndex;
    }
    return (bank % banks) * bank_size + (static_cast<std::size_t>(address) & (bank_size - 1));
}

// Storage and addressing helpers shared by every board.
class BoardBase : public Mapper {
public:
    BoardBase(CartridgeImage& image, std::size_t default_prg_ram)
        : prg_rom_(std::move(image.prg_rom)),
          chr_(std::move(image.chr_rom)),
          chr_is_ram_(chr_.empty()),
          header_mirroring_(image.mirroring) {
        if (chr_is_ram_) {
            chr_.assign(image.chr_ram_size != 0 ? image.chr_ram_size : kChr8K, 0);
        }
        prg_ram_.assign(image.prg_ram_size != 0 ? image.prg_ram_size : default_prg_ram, 0);
    }

    std::vector<std::uint8_t>& prg_ram() override { return prg_ram_; }

    Mirroring mirroring() const override { return header_mirroring_; }

protected:
    std::uint8_t prg_byte(std::size_t bank, std::size_t bank_size, std::uint16_t address) const {
        const std::size_t index = banked_index(prg_rom_.size(), bank, bank_size, address);
        return index == kNoIndex ? 0 : prg_rom_[index];
    }

    std::uint8_t chr_byte(std::size_t bank, std::size_t bank_size, std::uint16_t address) const {
        const std::size_t index = banked_index(chr_.size(), bank, bank_size, address);
        return index == kNoIndex ? 0 : chr_[index];
    }

    // CHR ROM ignores writes. Only CHR RAM stores them.
    void chr_store(std::size_t bank, std::size_t bank_size, std::uint16_t address,
                   std::uint8_t value) {
        if (!chr_is_ram_) {
            return;
        }
        const std::size_t index = banked_index(chr_.size(), bank, bank_size, address);
        if (index != kNoIndex) {
            chr_[index] = value;
        }
    }

    std::uint8_t ram_read(std::uint16_t address) const {
        if (address < kPrgRamBase || prg_ram_.empty()) {
            return 0;
        }
        return prg_ram_[static_cast<std::size_t>(address - kPrgRamBase) % prg_ram_.size()];
    }

    void ram_store(std::uint16_t address, std::uint8_t value) {
        if (address < kPrgRamBase || prg_ram_.empty()) {
            return;
        }
        prg_ram_[static_cast<std::size_t>(address - kPrgRamBase) % prg_ram_.size()] = value;
    }

    // $8000-$BFFF is the first 16 KiB bank and $C000-$FFFF is the last one.
    std::uint8_t fixed_prg_read(std::uint16_t address) const {
        if (address < 0x8000) {
            return ram_read(address);
        }
        return prg_byte(address < 0xC000 ? 0 : prg_last_bank(kPrg16K), kPrg16K, address);
    }

    std::size_t prg_last_bank(std::size_t bank_size) const {
        const std::size_t banks = prg_rom_.size() / bank_size;
        return banks == 0 ? 0 : banks - 1;
    }

    std::vector<std::uint8_t> prg_rom_;
    std::vector<std::uint8_t> chr_;
    bool chr_is_ram_;
    std::vector<std::uint8_t> prg_ram_;
    Mirroring header_mirroring_;
};

class Nrom final : public BoardBase {
public:
    explicit Nrom(CartridgeImage& image) : BoardBase(image, 0) {}

    std::uint8_t cpu_read(std::uint16_t address) override { return fixed_prg_read(address); }

    void cpu_write(std::uint16_t address, std::uint8_t value) override {
        if (address < 0x8000) {
            ram_store(address, value);
        }
    }

    std::uint8_t ppu_read(std::uint16_t address) override { return chr_byte(0, kChr8K, address); }

    void ppu_write(std::uint16_t address, std::uint8_t value) override {
        chr_store(0, kChr8K, address, value);
    }
};

// UxROM (mapper 2): switchable 16 KiB PRG bank at $8000, last bank fixed at $C000.
class Uxrom final : public BoardBase {
public:
    explicit Uxrom(CartridgeImage& image) : BoardBase(image, 0) {}

    std::uint8_t cpu_read(std::uint16_t address) override {
        if (address < 0x8000) {
            return ram_read(address);
        }
        if (address < 0xC000) {
            return prg_byte(bank_, kPrg16K, address);
        }
        return prg_byte(prg_last_bank(kPrg16K), kPrg16K, address);
    }

    void cpu_write(std::uint16_t address, std::uint8_t value) override {
        if (address < 0x8000) {
            ram_store(address, value);
        } else {
            bank_ = value & 0x0F;
        }
    }

    std::uint8_t ppu_read(std::uint16_t address) override { return chr_byte(0, kChr8K, address); }

    void ppu_write(std::uint16_t address, std::uint8_t value) override {
        chr_store(0, kChr8K, address, value);
    }

    void reset() override { bank_ = 0; }

private:
    std::size_t bank_ = 0;
};

// CNROM (mapper 3): switchable 8 KiB CHR bank, fixed PRG.
class Cnrom final : public BoardBase {
public:
    explicit Cnrom(CartridgeImage& image) : BoardBase(image, 0) {}

    std::uint8_t cpu_read(std::uint16_t address) override { return fixed_prg_read(address); }

    void cpu_write(std::uint16_t address, std::uint8_t value) override {
        if (address < 0x8000) {
            ram_store(address, value);
        } else {
            chr_bank_ = value & 0x03;
        }
    }

    std::uint8_t ppu_read(std::uint16_t address) override {
        return chr_byte(chr_bank_, kChr8K, address);
    }

    void ppu_write(std::uint16_t address, std::uint8_t value) override {
        chr_store(chr_bank_, kChr8K, address, value);
    }

    void reset() override { chr_bank_ = 0; }

private:
    std::size_t chr_bank_ = 0;
};

// MMC1 (mapper 1): five-bit serial loader into four registers.
class Mmc1 final : public BoardBase {
public:
    explicit Mmc1(CartridgeImage& image) : BoardBase(image, kPrg8K) {}

    std::uint8_t cpu_read(std::uint16_t address) override {
        if (address < 0x8000) {
            return ram_read(address);
        }
        const unsigned prg_mode = (control_ >> 2) & 3u;
        if (prg_mode <= 1) {
            // 32 KiB mode: the low bit of the bank number is ignored.
            return prg_byte((prg_bank_ & 0x0E) + (address < 0xC000 ? 0 : 1), kPrg16K, address);
        }
        if (prg_mode == 2) {
            return address < 0xC000 ? prg_byte(0, kPrg16K, address)
                                    : prg_byte(prg_bank_, kPrg16K, address);
        }
        return address < 0xC000 ? prg_byte(prg_bank_, kPrg16K, address)
                                : prg_byte(prg_last_bank(kPrg16K), kPrg16K, address);
    }

    void cpu_write(std::uint16_t address, std::uint8_t value) override {
        if (address < 0x8000) {
            ram_store(address, value);
            return;
        }
        // MMC1 ignores a write made on the cycle right after another write. A
        // read-modify-write instruction's final write falls on that cycle, so only
        // its dummy write of the old value takes effect.
        const bool consecutive = wrote_before_ && cpu_cycle_ == last_write_cycle_ + 1;
        wrote_before_ = true;
        last_write_cycle_ = cpu_cycle_;
        if (consecutive) {
            return;
        }
        if (value & 0x80) {
            shift_ = 0;
            shift_count_ = 0;
            control_ |= 0x0C;
            return;
        }
        shift_ = static_cast<std::uint8_t>(shift_ | ((value & 1) << shift_count_));
        if (++shift_count_ < 5) {
            return;
        }
        const std::uint8_t data = shift_;
        shift_ = 0;
        shift_count_ = 0;
        switch ((address >> 13) & 3) {
            case 0: control_ = data; break;
            case 1: chr0_ = data; break;
            case 2: chr1_ = data; break;
            default: prg_bank_ = data & 0x0F; break;
        }
    }

    std::uint8_t ppu_read(std::uint16_t address) override {
        return chr_byte(chr_bank_4k(address), kChr4K, address);
    }

    void ppu_write(std::uint16_t address, std::uint8_t value) override {
        chr_store(chr_bank_4k(address), kChr4K, address, value);
    }

    Mirroring mirroring() const override {
        switch (control_ & 3) {
            case 0: return Mirroring::SingleScreenLow;
            case 1: return Mirroring::SingleScreenHigh;
            case 2: return Mirroring::Vertical;
            default: return Mirroring::Horizontal;
        }
    }

    void reset() override {
        control_ = 0x0C;
        shift_ = 0;
        shift_count_ = 0;
        chr0_ = 0;
        chr1_ = 0;
        prg_bank_ = 0;
    }

private:
    // 4 KiB CHR bank index. In 8 KiB mode chr0 selects an even/odd pair and its low bit is ignored.
    std::size_t chr_bank_4k(std::uint16_t address) const {
        if (control_ & 0x10) {
            return address < 0x1000 ? chr0_ : chr1_;
        }
        return (chr0_ & 0x1E) | ((address >> 12) & 1);
    }

    std::uint8_t control_ = 0x0C;
    std::uint8_t chr0_ = 0;
    std::uint8_t chr1_ = 0;
    std::uint8_t prg_bank_ = 0;
    std::uint8_t shift_ = 0;
    unsigned shift_count_ = 0;
    bool wrote_before_ = false;
    std::uint64_t last_write_cycle_ = 0;
};

// MMC3 (mapper 4): bank switching, nametable mirroring, PRG RAM protect and a
// scanline IRQ counter clocked by PPU A12 rising edges.
class Mmc3 final : public BoardBase {
public:
    explicit Mmc3(CartridgeImage& image) : BoardBase(image, kPrg8K) { reset(); }

    std::uint8_t cpu_read(std::uint16_t address) override {
        if (address < 0x8000) {
            return ram_read(address);
        }
        return prg_byte(prg_bank_for(address), kPrg8K, address);
    }

    void cpu_write(std::uint16_t address, std::uint8_t value) override {
        if (address < 0x8000) {
            // Bit 6 of $A001 write-protects PRG RAM. The chip-enable bit (7) is not enforced.
            if (!(ram_protect_ & 0x40)) {
                ram_store(address, value);
            }
            return;
        }
        const bool even = (address & 1) == 0;
        switch ((address >> 13) & 3) {
            case 0:
                if (even) {
                    register_index_ = value & 7;
                    prg_mode_high_ = (value & 0x40) != 0;
                    chr_invert_ = (value & 0x80) != 0;
                } else {
                    regs_[register_index_] = value;
                }
                break;
            case 1:
                if (even) {
                    horizontal_ = (value & 1) != 0;
                } else {
                    ram_protect_ = value;
                }
                break;
            case 2:
                if (even) {
                    irq_latch_ = value;
                } else {
                    irq_counter_ = 0;
                    irq_reload_ = true;
                }
                break;
            default:
                if (even) {
                    irq_enabled_ = false;
                    irq_line_ = false;
                } else {
                    irq_enabled_ = true;
                }
                break;
        }
    }

    std::uint8_t ppu_read(std::uint16_t address) override {
        return chr_byte(chr_bank_for(address), kChr1K, address);
    }

    void ppu_write(std::uint16_t address, std::uint8_t value) override {
        chr_store(chr_bank_for(address), kChr1K, address, value);
    }

    void ppu_address(std::uint16_t address, std::uint64_t ppu_dot) override {
        if ((address & 0x1000) == 0) {
            if (a12_high_) {
                a12_high_ = false;
                a12_low_since_ = ppu_dot;
            }
            return;
        }
        if (!a12_high_ && ppu_dot - a12_low_since_ >= kA12FilterDots) {
            clock_irq_counter();
        }
        a12_high_ = true;
    }

    Mirroring mirroring() const override {
        if (header_mirroring_ == Mirroring::FourScreen) {
            return Mirroring::FourScreen;
        }
        return horizontal_ ? Mirroring::Horizontal : Mirroring::Vertical;
    }

    bool irq_asserted() const override { return irq_line_; }

    void reset() override {
        register_index_ = 0;
        prg_mode_high_ = false;
        chr_invert_ = false;
        regs_.fill(0);
        horizontal_ = header_mirroring_ == Mirroring::Horizontal;
        ram_protect_ = 0;
        irq_latch_ = 0;
        irq_counter_ = 0;
        irq_reload_ = false;
        irq_enabled_ = false;
        irq_line_ = false;
        a12_high_ = false;
        a12_low_since_ = 0;
    }

private:
    std::size_t prg_bank_for(std::uint16_t address) const {
        const std::size_t last = prg_last_bank(kPrg8K);
        const std::size_t second_last = last == 0 ? 0 : last - 1;
        switch ((address >> 13) & 3) {
            case 0: return prg_mode_high_ ? second_last : regs_[6];
            case 1: return regs_[7];
            case 2: return prg_mode_high_ ? regs_[6] : second_last;
            default: return last;
        }
    }

    // 1 KiB CHR bank for each 1 KiB slot. R0 and R1 each cover two slots, low bit ignored.
    std::size_t chr_bank_for(std::uint16_t address) const {
        const std::size_t slot = (address >> 10) & 7;
        const std::size_t layout = chr_invert_ ? (slot + 4) & 7 : slot;
        switch (layout) {
            case 0: return regs_[0] & 0xFE;
            case 1: return regs_[0] | 0x01;
            case 2: return regs_[1] & 0xFE;
            case 3: return regs_[1] | 0x01;
            default: return regs_[layout - 2];
        }
    }

    void clock_irq_counter() {
        if (irq_counter_ == 0 || irq_reload_) {
            irq_counter_ = irq_latch_;
            irq_reload_ = false;
        } else {
            --irq_counter_;
        }
        if (irq_counter_ == 0 && irq_enabled_) {
            irq_line_ = true;
        }
    }

    std::uint8_t register_index_ = 0;
    bool prg_mode_high_ = false;
    bool chr_invert_ = false;
    std::array<std::uint8_t, 8> regs_{};
    bool horizontal_ = false;
    std::uint8_t ram_protect_ = 0;
    std::uint8_t irq_latch_ = 0;
    std::uint8_t irq_counter_ = 0;
    bool irq_reload_ = false;
    bool irq_enabled_ = false;
    bool irq_line_ = false;
    bool a12_high_ = false;
    std::uint64_t a12_low_since_ = 0;
};

}  // namespace

std::unique_ptr<Mapper> create_mapper(CartridgeImage image, std::string& error) {
    switch (image.mapper_id) {
        case 0: return std::make_unique<Nrom>(image);
        case 1: return std::make_unique<Mmc1>(image);
        case 2: return std::make_unique<Uxrom>(image);
        case 3: return std::make_unique<Cnrom>(image);
        case 4: return std::make_unique<Mmc3>(image);
        default:
            error = "unsupported mapper " + std::to_string(static_cast<unsigned>(image.mapper_id));
            return nullptr;
    }
}

}  // namespace pixelpop::nes
