#pragma once

#include "pixelpop/cpu/mos6502.hpp"
#include "pixelpop/nes/apu.hpp"
#include "pixelpop/nes/cartridge.hpp"
#include "pixelpop/nes/mapper.hpp"
#include "pixelpop/nes/ppu.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pixelpop::nes {

// Standard controller bits, in the order the pad shifts them out.
namespace pad {
inline constexpr std::uint8_t A = 0x01;
inline constexpr std::uint8_t B = 0x02;
inline constexpr std::uint8_t Select = 0x04;
inline constexpr std::uint8_t Start = 0x08;
inline constexpr std::uint8_t Up = 0x10;
inline constexpr std::uint8_t Down = 0x20;
inline constexpr std::uint8_t Left = 0x40;
inline constexpr std::uint8_t Right = 0x80;
}  // namespace pad

// A complete NTSC NES: 2C02 PPU, 2A03 CPU and APU, 2 KiB of work RAM, two
// controllers, and a cartridge. Every CPU bus access first advances the rest of
// the machine by one CPU cycle (three PPU dots and one APU cycle), so the
// interrupt lines and DMA stalls stay in step with the CPU.
class Console {
public:
    // Returns nullptr and sets error if the cartridge cannot be run.
    static std::unique_ptr<Console> create(CartridgeImage image, std::string& error);

    ~Console();
    Console(const Console&) = delete;
    Console& operator=(const Console&) = delete;

    // Soft reset: keeps work RAM and battery-backed RAM, as the hardware does.
    void reset();

    // Runs until the PPU completes a frame. Returns false if the CPU has jammed
    // (after a KIL opcode), in which case no further frames will be produced.
    bool run_frame();

    // Live button state of a controller (pad 0 or 1), using the pad:: bits.
    void set_buttons(int pad_index, std::uint8_t buttons);

    // 256 x 240 colours, 0xRRGGBB, row-major.
    const std::uint32_t* framebuffer() const { return ppu_.framebuffer(); }

    // Audio output rate, and a drain of the samples produced so far.
    void set_audio_sample_rate(double hz) { apu_.set_sample_rate(hz); }
    void take_audio(std::vector<float>& out) { apu_.take_samples(out); }

    // Battery-backed PRG RAM, for save files. Empty when the cartridge has none.
    std::vector<std::uint8_t>& save_ram() { return mapper_->prg_ram(); }

    // Reads CPU memory without side effects, for debuggers and trace logs.
    // PPU and APU registers return the open-bus value instead of being read.
    std::uint8_t peek(std::uint16_t address) const;

    pixelpop::cpu::Mos6502& cpu() { return *cpu_; }
    const pixelpop::cpu::Mos6502& cpu() const { return *cpu_; }
    std::uint64_t frames() const { return frames_; }
    bool jammed() const { return cpu_->jammed(); }

private:
    class CpuBus;

    explicit Console(std::unique_ptr<Mapper> mapper);

    // Advances one CPU cycle of machine time.
    void tick();
    void update_nmi();
    void update_irq();
    void service_dmc_dma();

    std::uint8_t read_bus(std::uint16_t address);
    void write_bus(std::uint16_t address, std::uint8_t value);
    std::uint8_t read_pad(int index);
    void oam_dma(std::uint8_t page);

    std::unique_ptr<Mapper> mapper_;
    Ppu ppu_;
    Apu apu_;
    std::array<std::uint8_t, 0x800> ram_{};

    std::array<std::uint8_t, 2> pad_state_{};  // Live button state.
    std::array<std::uint8_t, 2> pad_shift_{};  // Copy shifted out by reads while strobe is low.
    bool strobe_ = false;
    std::uint8_t open_bus_ = 0;
    bool nmi_previous_ = false;
    bool dma_busy_ = false;  // Set while an OAM or DMC transfer is stealing cycles.
    std::uint64_t machine_cycles_ = 0;
    std::uint64_t frames_ = 0;

    std::unique_ptr<CpuBus> bus_;
    std::unique_ptr<pixelpop::cpu::Mos6502> cpu_;
};

}  // namespace pixelpop::nes
