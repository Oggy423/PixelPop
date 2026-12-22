#include "pixelpop/nes/ppu.hpp"

#include "pixelpop/nes/mapper.hpp"
#include "pixelpop/nes/palette.hpp"

namespace pixelpop::nes {

namespace {

constexpr int PreRenderLine = -1;
constexpr int VblankLine = 241;
constexpr int LastLine = 260;
constexpr int LastDot = 340;

}  // namespace

Ppu::Ppu() {
    reset();
}

void Ppu::reset() {
    ctrl_ = 0;
    mask_ = 0;
    status_ = 0;
    write_toggle_ = false;
    v_ = 0;
    t_ = 0;
    fine_x_ = 0;
    io_latch_ = 0;
    read_buffer_ = 0;
    scanline_ = 0;
    cycle_ = 0;
    frame_ = 0;
    dot_ = 0;
    frame_ready_ = false;
    suppress_vblank_ = false;
    next_tile_ = 0;
    next_attr_ = 0;
    next_pattern_lo_ = 0;
    next_pattern_hi_ = 0;
    shift_pattern_lo_ = 0;
    shift_pattern_hi_ = 0;
    shift_attr_lo_ = 0;
    shift_attr_hi_ = 0;
    sprite_count_ = 0;
    next_sprite_count_ = 0;
}

// ---- CPU register interface -------------------------------------------------

std::uint8_t Ppu::read(std::uint16_t reg) {
    switch (reg & 7) {
        case 2: {  // PPUSTATUS: the low five bits come from the open bus.
            const auto value = static_cast<std::uint8_t>((status_ & 0xE0) | (io_latch_ & 0x1F));
            status_ = static_cast<std::uint8_t>(status_ & ~0x80);
            write_toggle_ = false;
            // A read on the first dots of vblank hides the flag and its NMI.
            if (scanline_ == VblankLine && cycle_ <= 1) {
                suppress_vblank_ = true;
            }
            io_latch_ = value;
            return value;
        }
        case 4:  // OAMDATA
            io_latch_ = oam_[oam_addr_];
            return io_latch_;
        case 7: {  // PPUDATA: reads below $3F00 are delayed by one read.
            const auto address = static_cast<std::uint16_t>(v_ & 0x3FFF);
            std::uint8_t value;
            if (address < 0x3F00) {
                value = read_buffer_;
                read_buffer_ = bus_read(address);
            } else {
                value = static_cast<std::uint8_t>(palette_[palette_index(address)] | (io_latch_ & 0xC0));
                read_buffer_ = bus_read(static_cast<std::uint16_t>(address - 0x1000));
            }
            v_ = static_cast<std::uint16_t>((v_ + ((ctrl_ & 0x04) ? 32 : 1)) & 0x7FFF);
            io_latch_ = value;
            return value;
        }
        default:
            return io_latch_;  // Write-only registers return the open bus.
    }
}

void Ppu::write(std::uint16_t reg, std::uint8_t value) {
    io_latch_ = value;
    switch (reg & 7) {
        case 0:  // PPUCTRL
            ctrl_ = value;
            t_ = static_cast<std::uint16_t>((t_ & ~0x0C00) | ((value & 0x03) << 10));
            break;
        case 1:  // PPUMASK
            mask_ = value;
            break;
        case 3:  // OAMADDR
            oam_addr_ = value;
            break;
        case 4:  // OAMDATA
            oam_[oam_addr_] = value;
            ++oam_addr_;
            break;
        case 5:  // PPUSCROLL
            if (!write_toggle_) {
                fine_x_ = value & 0x07;
                t_ = static_cast<std::uint16_t>((t_ & ~0x001F) | (value >> 3));
            } else {
                t_ = static_cast<std::uint16_t>((t_ & ~0x73E0) | ((value & 0x07) << 12) | ((value & 0xF8) << 2));
            }
            write_toggle_ = !write_toggle_;
            break;
        case 6:  // PPUADDR
            if (!write_toggle_) {
                t_ = static_cast<std::uint16_t>((t_ & 0x00FF) | ((value & 0x3F) << 8));
            } else {
                t_ = static_cast<std::uint16_t>((t_ & 0xFF00) | value);
                v_ = t_;
                // The address bus follows v, so MMC3 sees this change as A12 edges.
                if (mapper_ != nullptr) {
                    mapper_->ppu_address(static_cast<std::uint16_t>(v_ & 0x3FFF), dot_);
                }
            }
            write_toggle_ = !write_toggle_;
            break;
        case 7: {  // PPUDATA
            bus_write(static_cast<std::uint16_t>(v_ & 0x3FFF), value);
            v_ = static_cast<std::uint16_t>((v_ + ((ctrl_ & 0x04) ? 32 : 1)) & 0x7FFF);
            break;
        }
        default:
            break;
    }
}

void Ppu::oam_dma_write(std::uint8_t value) {
    oam_[oam_addr_] = value;
    ++oam_addr_;
}

bool Ppu::take_frame_ready() {
    const bool ready = frame_ready_;
    frame_ready_ = false;
    return ready;
}

// ---- Memory bus --------------------------------------------------------------

std::uint8_t Ppu::bus_read(std::uint16_t address) {
    address = static_cast<std::uint16_t>(address & 0x3FFF);
    mapper_->ppu_address(address, dot_);
    if (address < 0x2000) {
        return mapper_->ppu_read(address);
    }
    if (address < 0x3F00) {
        return vram_[nametable_index(address)];
    }
    return palette_[palette_index(address)];
}

void Ppu::bus_write(std::uint16_t address, std::uint8_t value) {
    address = static_cast<std::uint16_t>(address & 0x3FFF);
    mapper_->ppu_address(address, dot_);
    if (address < 0x2000) {
        mapper_->ppu_write(address, value);
    } else if (address < 0x3F00) {
        vram_[nametable_index(address)] = value;
    } else {
        palette_[palette_index(address)] = static_cast<std::uint8_t>(value & 0x3F);
    }
}

std::size_t Ppu::nametable_index(std::uint16_t address) const {
    const auto n = static_cast<std::size_t>((address - 0x2000) & 0x0FFF);
    const std::size_t table = n >> 10;
    const std::size_t offset = n & 0x3FF;
    std::size_t bank = 0;
    switch (mapper_->mirroring()) {
        case Mirroring::Horizontal:
            bank = table >> 1;
            break;
        case Mirroring::Vertical:
            bank = table & 1;
            break;
        case Mirroring::SingleScreenLow:
            bank = 0;
            break;
        case Mirroring::SingleScreenHigh:
            bank = 1;
            break;
        case Mirroring::FourScreen:
            return n;
    }
    return bank * 0x400 + offset;
}

std::size_t Ppu::palette_index(std::uint16_t address) const {
    std::size_t index = address & 0x1F;
    // $3F10, $3F14, $3F18 and $3F1C are mirrors of the background entries.
    if (index >= 0x10 && (index & 0x03) == 0) {
        index -= 0x10;
    }
    return index;
}

// ---- Scrolling (loopy v and t registers) -------------------------------------

void Ppu::increment_coarse_x() {
    if ((v_ & 0x001F) == 31) {
        v_ = static_cast<std::uint16_t>(v_ & ~0x001F);
        v_ ^= 0x0400;
    } else {
        ++v_;
    }
}

void Ppu::increment_fine_y() {
    if ((v_ & 0x7000) != 0x7000) {
        v_ = static_cast<std::uint16_t>(v_ + 0x1000);
        return;
    }
    v_ = static_cast<std::uint16_t>(v_ & ~0x7000);
    int coarse_y = (v_ & 0x03E0) >> 5;
    if (coarse_y == 29) {
        coarse_y = 0;
        v_ ^= 0x0800;
    } else if (coarse_y == 31) {
        coarse_y = 0;
    } else {
        ++coarse_y;
    }
    v_ = static_cast<std::uint16_t>((v_ & ~0x03E0) | (coarse_y << 5));
}

void Ppu::transfer_horizontal() {
    v_ = static_cast<std::uint16_t>((v_ & ~0x041F) | (t_ & 0x041F));
}

void Ppu::transfer_vertical() {
    v_ = static_cast<std::uint16_t>((v_ & ~0x7BE0) | (t_ & 0x7BE0));
}

// ---- Rendering ---------------------------------------------------------------

void Ppu::tick() {
    process_dot();
    advance_clock();
}

void Ppu::advance_clock() {
    ++dot_;
    ++cycle_;
    // On odd frames with rendering on, the pre-render line is one dot shorter:
    // dot 340 is skipped and the line ends after dot 339.
    if (scanline_ == PreRenderLine && cycle_ == LastDot && (frame_ & 1) && rendering_enabled()) {
        cycle_ = LastDot + 1;
    }
    if (cycle_ > LastDot) {
        cycle_ = 0;
        ++scanline_;
        if (scanline_ > LastLine) {
            scanline_ = PreRenderLine;
            ++frame_;
        }
        if (scanline_ == VblankLine && cycle_ == 0) {
            frame_ready_ = true;
        }
    }
}

void Ppu::process_dot() {
    const bool visible = scanline_ >= 0 && scanline_ < Height;
    const bool prerender = scanline_ == PreRenderLine;
    const bool render_line = visible || prerender;

    if (scanline_ == VblankLine && cycle_ == 1) {
        if (!suppress_vblank_) {
            status_ = static_cast<std::uint8_t>(status_ | 0x80);
        }
        suppress_vblank_ = false;
    }
    if (prerender && cycle_ == 1) {
        status_ = static_cast<std::uint8_t>(status_ & 0x1F);  // Clears vblank, sprite 0 hit and overflow.
    }

    if (rendering_enabled() && render_line) {
        if ((cycle_ >= 2 && cycle_ <= 257) || (cycle_ >= 322 && cycle_ <= 337)) {
            shift_registers();
        }
        if ((cycle_ >= 1 && cycle_ <= 256) || (cycle_ >= 321 && cycle_ <= 336)) {
            const int phase = (cycle_ - 1) % 8;
            if (phase == 0) {
                load_background_shifters();
            }
            fetch_background(phase);
            if (phase == 7) {
                increment_coarse_x();
            }
        }
        if (cycle_ == 256) {
            increment_fine_y();
        }
        if (cycle_ == 257) {
            transfer_horizontal();
            evaluate_sprites(scanline_ + 1);
        }
        if (cycle_ >= 257 && cycle_ <= 320) {
            fetch_sprite_pattern(cycle_);
        }
        if (prerender && cycle_ >= 280 && cycle_ <= 304) {
            transfer_vertical();
        }
        if (cycle_ == 321) {
            sprites_ = next_sprites_;
            sprite_count_ = next_sprite_count_;
        }
    }

    if (visible && cycle_ >= 1 && cycle_ <= 256) {
        output_pixel();
    }
}

void Ppu::shift_registers() {
    shift_pattern_lo_ = static_cast<std::uint16_t>(shift_pattern_lo_ << 1);
    shift_pattern_hi_ = static_cast<std::uint16_t>(shift_pattern_hi_ << 1);
    shift_attr_lo_ = static_cast<std::uint16_t>(shift_attr_lo_ << 1);
    shift_attr_hi_ = static_cast<std::uint16_t>(shift_attr_hi_ << 1);
}

void Ppu::load_background_shifters() {
    shift_pattern_lo_ = static_cast<std::uint16_t>((shift_pattern_lo_ & 0xFF00) | next_pattern_lo_);
    shift_pattern_hi_ = static_cast<std::uint16_t>((shift_pattern_hi_ & 0xFF00) | next_pattern_hi_);
    shift_attr_lo_ = static_cast<std::uint16_t>((shift_attr_lo_ & 0xFF00) | ((next_attr_ & 1) ? 0xFF : 0x00));
    shift_attr_hi_ = static_cast<std::uint16_t>((shift_attr_hi_ & 0xFF00) | ((next_attr_ & 2) ? 0xFF : 0x00));
}

void Ppu::fetch_background(int phase) {
    const std::uint16_t pattern_base = (ctrl_ & 0x10) ? 0x1000 : 0x0000;
    const int fine_y = (v_ >> 12) & 0x07;
    switch (phase) {
        case 0:
            next_tile_ = bus_read(static_cast<std::uint16_t>(0x2000 | (v_ & 0x0FFF)));
            break;
        case 2: {
            const auto attr_address = static_cast<std::uint16_t>(
                0x23C0 | (v_ & 0x0C00) | ((v_ >> 4) & 0x38) | ((v_ >> 2) & 0x07));
            std::uint8_t attr = bus_read(attr_address);
            if (v_ & 0x40) {
                attr = static_cast<std::uint8_t>(attr >> 4);  // Coarse Y bit 1 selects the high pair.
            }
            if (v_ & 0x02) {
                attr = static_cast<std::uint8_t>(attr >> 2);  // Coarse X bit 1 selects the right pair.
            }
            next_attr_ = attr & 0x03;
            break;
        }
        case 4:
            next_pattern_lo_ = bus_read(static_cast<std::uint16_t>(pattern_base + next_tile_ * 16 + fine_y));
            break;
        case 6:
            next_pattern_hi_ = bus_read(static_cast<std::uint16_t>(pattern_base + next_tile_ * 16 + fine_y + 8));
            break;
        default:
            break;
    }
}

void Ppu::evaluate_sprites(int target_line) {
    const int height = (ctrl_ & 0x20) ? 16 : 8;
    next_sprite_count_ = 0;
    for (int i = 0; i < 64; ++i) {
        const int y = oam_[i * 4];
        // A sprite with Y byte y is drawn starting on line y + 1.
        int row = target_line - (y + 1);
        if (row < 0 || row >= height) {
            continue;
        }
        if (next_sprite_count_ == 8) {
            status_ = static_cast<std::uint8_t>(status_ | 0x20);  // Sprite overflow.
            break;
        }

        const std::uint8_t tile = oam_[i * 4 + 1];
        const std::uint8_t attr = oam_[i * 4 + 2];
        SpriteSlot& slot = next_sprites_[next_sprite_count_];
        slot.attr = attr;
        slot.x = oam_[i * 4 + 3];
        slot.is_sprite0 = (i == 0);

        if (attr & 0x80) {
            row = height - 1 - row;  // Vertical flip.
        }
        int address = 0;
        if (height == 8) {
            const int table = (ctrl_ & 0x08) ? 0x1000 : 0x0000;
            address = table + tile * 16 + row;
        } else {
            const int table = (tile & 1) ? 0x1000 : 0x0000;
            int tile_index = tile & 0xFE;
            if (row >= 8) {
                ++tile_index;
                row -= 8;
            }
            address = table + tile_index * 16 + row;
        }
        slot.address_lo = static_cast<std::uint16_t>(address);
        ++next_sprite_count_;
    }
}

void Ppu::fetch_sprite_pattern(int cycle) {
    const int slot = (cycle - 257) / 8;
    const int sub = (cycle - 257) % 8;

    if (sub == 0 || sub == 2) {
        // Unused nametable fetches, kept so the bus sees the same addresses.
        bus_read(static_cast<std::uint16_t>(0x2000 | (v_ & 0x0FFF)));
        return;
    }
    if (sub != 4 && sub != 6) {
        return;
    }

    const bool real = slot < next_sprite_count_;
    // Empty slots fetch tile $FF, as the hardware does.
    const std::uint16_t address = real ? next_sprites_[slot].address_lo
                                       : static_cast<std::uint16_t>(((ctrl_ & 0x08) ? 0x1000 : 0x0000) + 0x0FF0);
    if (sub == 4) {
        const std::uint8_t value = bus_read(address);
        if (real) {
            next_sprites_[slot].pattern_lo = value;
        }
    } else {
        const std::uint8_t value = bus_read(static_cast<std::uint16_t>(address + 8));
        if (real) {
            next_sprites_[slot].pattern_hi = value;
        }
    }
}

void Ppu::output_pixel() {
    const int x = cycle_ - 1;
    const int y = scanline_;
    std::uint8_t index = palette_[0];

    if (rendering_enabled()) {
        const bool bg_visible = (mask_ & 0x08) && (x >= 8 || (mask_ & 0x02));
        const bool spr_visible = (mask_ & 0x10) && (x >= 8 || (mask_ & 0x04));

        const auto mux = static_cast<std::uint16_t>(0x8000 >> fine_x_);
        int bg_pixel = 0;
        int bg_palette = 0;
        if (bg_visible) {
            bg_pixel = ((shift_pattern_lo_ & mux) ? 1 : 0) | ((shift_pattern_hi_ & mux) ? 2 : 0);
            bg_palette = ((shift_attr_lo_ & mux) ? 1 : 0) | ((shift_attr_hi_ & mux) ? 2 : 0);
        }

        int spr_pixel = 0;
        int spr_palette = 0;
        bool spr_behind = false;
        bool spr_is_zero = false;
        if (spr_visible) {
            for (int i = 0; i < sprite_count_; ++i) {
                const SpriteSlot& s = sprites_[i];
                const int sx = x - s.x;
                if (sx < 0 || sx >= 8) {
                    continue;
                }
                const int bit = (s.attr & 0x40) ? sx : 7 - sx;  // Bit 6 is horizontal flip.
                const int pixel = (((s.pattern_hi >> bit) & 1) << 1) | ((s.pattern_lo >> bit) & 1);
                if (pixel == 0) {
                    continue;
                }
                spr_pixel = pixel;
                spr_palette = s.attr & 0x03;
                spr_behind = (s.attr & 0x20) != 0;
                spr_is_zero = s.is_sprite0;
                break;
            }
        }

        // Sprite 0 hit: an opaque sprite 0 pixel over an opaque background
        // pixel. It never happens at x = 255. Clipping is already handled by
        // the visibility checks above.
        if (spr_is_zero && bg_pixel != 0 && x != 255 && (status_ & 0x40) == 0) {
            status_ = static_cast<std::uint8_t>(status_ | 0x40);
        }

        const std::size_t bg_addr = 0x3F00 + static_cast<std::size_t>((bg_palette << 2) | bg_pixel);
        const std::size_t spr_addr = 0x3F10 + static_cast<std::size_t>((spr_palette << 2) | spr_pixel);
        if (bg_pixel == 0 && spr_pixel == 0) {
            index = palette_[0];
        } else if (spr_pixel == 0) {
            index = palette_[palette_index(static_cast<std::uint16_t>(bg_addr))];
        } else if (bg_pixel == 0) {
            index = palette_[palette_index(static_cast<std::uint16_t>(spr_addr))];
        } else {
            index = spr_behind ? palette_[palette_index(static_cast<std::uint16_t>(bg_addr))]
                               : palette_[palette_index(static_cast<std::uint16_t>(spr_addr))];
        }
    }

    const std::uint8_t colour = index & ((mask_ & 0x01) ? 0x30 : 0x3F);  // Bit 0 is greyscale.
    framebuffer_[static_cast<std::size_t>(y * Width + x)] = kNesPalette[colour & 0x3F];
}

}  // namespace pixelpop::nes
