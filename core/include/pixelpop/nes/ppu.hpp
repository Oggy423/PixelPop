#pragma once

#include "pixelpop/nes/cartridge.hpp"

#include <array>
#include <cstdint>

namespace pixelpop::nes {

class Mapper;

// Ricoh 2C02 (NTSC). Runs one dot per tick(): 341 dots per scanline, 262
// scanlines per frame, with an odd-frame dot skip when rendering is on.
// Background uses the usual fetch pipeline and shift registers. Sprites are
// evaluated at dot 257 and their pattern fetches happen at the real dots, so the
// MMC3 A12 counter sees the same addresses as on hardware.
class Ppu {
public:
    static constexpr int Width = 256;
    static constexpr int Height = 240;

    Ppu();

    void connect(Mapper& mapper) { mapper_ = &mapper; }
    void reset();

    // CPU register access. reg is 0-7 (the console mirrors $2000-$3FFF).
    std::uint8_t read(std::uint16_t reg);
    void write(std::uint16_t reg, std::uint8_t value);

    // OAMDMA writes ($4014) land here, one byte per call, advancing OAMADDR.
    void oam_dma_write(std::uint8_t value);

    void tick();

    // True while vblank is set and NMI is enabled. The console raises an NMI on the rising edge.
    bool nmi_output() const { return (status_ & 0x80) != 0 && (ctrl_ & 0x80) != 0; }

    // Returns true once per frame, when the picture is complete.
    bool take_frame_ready();

    // 256 x 240 colours as 0xRRGGBB, row-major.
    const std::uint32_t* framebuffer() const { return framebuffer_.data(); }

    std::uint64_t dot_count() const { return dot_; }

private:
    struct SpriteSlot {
        std::uint8_t x = 0;
        std::uint8_t attr = 0;
        std::uint8_t pattern_lo = 0;
        std::uint8_t pattern_hi = 0;
        std::uint16_t address_lo = 0;  // Pattern address for the low plane; high plane is +8.
        bool is_sprite0 = false;
    };

    bool rendering_enabled() const { return (mask_ & 0x18) != 0; }

    // Memory bus seen by the PPU.
    std::uint8_t bus_read(std::uint16_t address);
    void bus_write(std::uint16_t address, std::uint8_t value);
    std::size_t nametable_index(std::uint16_t address) const;
    std::size_t palette_index(std::uint16_t address) const;

    // Scrolling (loopy registers v and t).
    void increment_coarse_x();
    void increment_fine_y();
    void transfer_horizontal();
    void transfer_vertical();

    // Rendering.
    void process_dot();
    void shift_registers();
    void load_background_shifters();
    void fetch_background(int phase);
    void output_pixel();
    void evaluate_sprites(int target_line);
    void fetch_sprite_pattern(int cycle);
    void advance_clock();

    Mapper* mapper_ = nullptr;

    // Registers.
    std::uint8_t ctrl_ = 0;
    std::uint8_t mask_ = 0;
    std::uint8_t status_ = 0;
    std::uint8_t oam_addr_ = 0;
    std::uint8_t io_latch_ = 0;
    std::uint8_t read_buffer_ = 0;
    bool write_toggle_ = false;
    std::uint16_t v_ = 0;
    std::uint16_t t_ = 0;
    std::uint8_t fine_x_ = 0;

    // Memory.
    std::array<std::uint8_t, 0x100> oam_{};
    std::array<std::uint8_t, 4096> vram_{};  // Two 1 KiB tables, or four with four-screen mirroring.
    std::array<std::uint8_t, 32> palette_{};

    // Timing.
    int scanline_ = 0;
    int cycle_ = 0;
    std::uint64_t frame_ = 0;
    std::uint64_t dot_ = 0;
    bool frame_ready_ = false;
    bool suppress_vblank_ = false;

    // Background pipeline.
    std::uint8_t next_tile_ = 0;
    std::uint8_t next_attr_ = 0;
    std::uint8_t next_pattern_lo_ = 0;
    std::uint8_t next_pattern_hi_ = 0;
    std::uint16_t shift_pattern_lo_ = 0;
    std::uint16_t shift_pattern_hi_ = 0;
    std::uint16_t shift_attr_lo_ = 0;
    std::uint16_t shift_attr_hi_ = 0;

    // Sprites: slots for the current line, and those being prepared for the next.
    std::array<SpriteSlot, 8> sprites_{};
    std::array<SpriteSlot, 8> next_sprites_{};
    int sprite_count_ = 0;
    int next_sprite_count_ = 0;

    std::array<std::uint32_t, Width * Height> framebuffer_{};
};

}  // namespace pixelpop::nes
