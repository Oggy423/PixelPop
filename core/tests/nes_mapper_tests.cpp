#include "test_harness.hpp"

#include "pixelpop/nes/cartridge.hpp"
#include "pixelpop/nes/mapper.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace {

using pixelpop::nes::CartridgeImage;
using pixelpop::nes::create_mapper;
using pixelpop::nes::Mapper;
using pixelpop::nes::Mirroring;

// Every PRG byte holds its bank number and every CHR byte holds its 1 KiB bank
// number, so tests can read back which bank a window is showing.
CartridgeImage make_image(std::uint8_t mapper_id, std::size_t prg_size, std::size_t prg_bank_size,
                          std::size_t chr_size) {
    CartridgeImage image;
    image.mapper_id = mapper_id;
    image.prg_rom.resize(prg_size);
    for (std::size_t i = 0; i < prg_size; ++i) {
        image.prg_rom[i] = static_cast<std::uint8_t>(i / prg_bank_size);
    }
    image.chr_rom.resize(chr_size);
    for (std::size_t i = 0; i < chr_size; ++i) {
        image.chr_rom[i] = static_cast<std::uint8_t>(i / 0x400);
    }
    return image;
}

std::unique_ptr<Mapper> build(CartridgeImage image) {
    std::string error;
    return create_mapper(std::move(image), error);
}

// Five serial writes, LSB first, to the MMC1 register selected by the address.
void mmc1_load(Mapper& m, std::uint16_t address, std::uint8_t value) {
    for (int bit = 0; bit < 5; ++bit) {
        m.cpu_write(address, static_cast<std::uint8_t>((value >> bit) & 1));
    }
}

// One PPU A12 rising edge, with A12 low for 10 dots first (passes the MMC3 filter).
std::uint64_t a12_rise(Mapper& m, std::uint64_t dot) {
    m.ppu_address(0x0000, dot);
    m.ppu_address(0x1000, dot + 10);
    return dot + 20;
}

// MMC3 with latch 3, reload pending and IRQ enabled.
void mmc3_arm_irq(Mapper& m, std::uint8_t latch) {
    m.cpu_write(0xC000, latch);
    m.cpu_write(0xC001, 0);
    m.cpu_write(0xE001, 0);
}

}  // namespace

PP_TEST(nrom_16k_prg_mirrors_into_c000) {
    CartridgeImage image = make_image(0, 0x4000, 0x4000, 0x2000);
    image.prg_rom[0x0000] = 0xAB;
    image.prg_rom[0x3FFF] = 0xCD;
    auto m = build(std::move(image));
    PP_CHECK_EQ(m->cpu_read(0x8000), 0xAB);
    PP_CHECK_EQ(m->cpu_read(0xBFFF), 0xCD);
    PP_CHECK_EQ(m->cpu_read(0xC000), 0xAB);
    PP_CHECK_EQ(m->cpu_read(0xFFFF), 0xCD);
}

PP_TEST(nrom_32k_prg_maps_second_bank_to_c000) {
    auto m = build(make_image(0, 0x8000, 0x4000, 0x2000));
    PP_CHECK_EQ(m->cpu_read(0x8000), 0);
    PP_CHECK_EQ(m->cpu_read(0xC000), 1);
}

PP_TEST(nrom_chr_rom_ignores_writes_and_chr_ram_accepts_them) {
    auto rom = build(make_image(0, 0x4000, 0x4000, 0x2000));
    rom->ppu_write(0x0010, 0xFF);
    PP_CHECK_EQ(rom->ppu_read(0x0010), 0);

    auto ram = build(make_image(0, 0x4000, 0x4000, 0));
    ram->ppu_write(0x1FFF, 0x77);
    PP_CHECK_EQ(ram->ppu_read(0x1FFF), 0x77);
    PP_CHECK_EQ(ram->ppu_read(0x0000), 0);
}

PP_TEST(nrom_prg_ram_exists_only_when_header_reports_it) {
    auto none = build(make_image(0, 0x4000, 0x4000, 0x2000));
    PP_CHECK(none->prg_ram().empty());
    none->cpu_write(0x6000, 0x42);
    PP_CHECK_EQ(none->cpu_read(0x6000), 0);

    CartridgeImage image = make_image(0, 0x4000, 0x4000, 0x2000);
    image.prg_ram_size = 0x2000;
    auto ram = build(std::move(image));
    ram->cpu_write(0x6000, 0x42);
    PP_CHECK_EQ(ram->cpu_read(0x6000), 0x42);
    PP_CHECK_EQ(ram->prg_ram().size(), std::size_t{0x2000});
    PP_CHECK_EQ(ram->prg_ram()[0], 0x42);
}

PP_TEST(nrom_reports_header_mirroring) {
    CartridgeImage image = make_image(0, 0x4000, 0x4000, 0x2000);
    image.mirroring = Mirroring::Vertical;
    auto m = build(std::move(image));
    PP_CHECK(m->mirroring() == Mirroring::Vertical);
}

PP_TEST(uxrom_switches_low_bank_and_fixes_last_bank) {
    auto m = build(make_image(2, 0x20000, 0x4000, 0));
    PP_CHECK_EQ(m->cpu_read(0x8000), 0);
    PP_CHECK_EQ(m->cpu_read(0xC000), 7);
    m->cpu_write(0x8000, 3);
    PP_CHECK_EQ(m->cpu_read(0x8000), 3);
    PP_CHECK_EQ(m->cpu_read(0xBFFF), 3);
    PP_CHECK_EQ(m->cpu_read(0xC000), 7);
    m->ppu_write(0x0123, 0x5A);
    PP_CHECK_EQ(m->ppu_read(0x0123), 0x5A);
}

PP_TEST(cnrom_switches_chr_bank_and_keeps_prg_fixed) {
    auto m = build(make_image(3, 0x8000, 0x4000, 0x8000));
    PP_CHECK_EQ(m->cpu_read(0x8000), 0);
    PP_CHECK_EQ(m->cpu_read(0xC000), 1);
    PP_CHECK_EQ(m->ppu_read(0x0000), 0);

    m->cpu_write(0x8000, 2);
    PP_CHECK_EQ(m->ppu_read(0x0000), 16);
    PP_CHECK_EQ(m->ppu_read(0x1FFF), 23);

    m->ppu_write(0x0000, 0xEE);
    PP_CHECK_EQ(m->ppu_read(0x0000), 16);

    m->cpu_write(0x8000, 3);
    PP_CHECK_EQ(m->ppu_read(0x0000), 24);
}

PP_TEST(mmc1_serial_write_sets_prg_bank_and_keeps_last_bank_fixed) {
    auto m = build(make_image(1, 0x40000, 0x4000, 0x2000));
    mmc1_load(*m, 0xE000, 5);
    PP_CHECK_EQ(m->cpu_read(0x8000), 5);
    PP_CHECK_EQ(m->cpu_read(0xC000), 15);

    mmc1_load(*m, 0xE000, 0x15);  // bit 4 (PRG RAM disable) is ignored
    PP_CHECK_EQ(m->cpu_read(0x8000), 5);
}

PP_TEST(mmc1_control_register_selects_mirroring) {
    auto m = build(make_image(1, 0x8000, 0x4000, 0x2000));
    PP_CHECK(m->mirroring() == Mirroring::SingleScreenLow);  // power-on control 0x0C
    mmc1_load(*m, 0x8000, 2);
    PP_CHECK(m->mirroring() == Mirroring::Vertical);
    mmc1_load(*m, 0x8000, 3);
    PP_CHECK(m->mirroring() == Mirroring::Horizontal);
    mmc1_load(*m, 0x8000, 1);
    PP_CHECK(m->mirroring() == Mirroring::SingleScreenHigh);
    mmc1_load(*m, 0x8000, 0);
    PP_CHECK(m->mirroring() == Mirroring::SingleScreenLow);
}

PP_TEST(mmc1_prg_modes_reset_bit_and_stray_bits) {
    auto m = build(make_image(1, 0x40000, 0x4000, 0x2000));
    mmc1_load(*m, 0x8000, 0x00);  // PRG mode 0: 32 KiB switching
    mmc1_load(*m, 0xE000, 6);     // 32 KiB bank 3 = 16 KiB banks 6 and 7
    PP_CHECK_EQ(m->cpu_read(0x8000), 6);
    PP_CHECK_EQ(m->cpu_read(0xC000), 7);

    mmc1_load(*m, 0x8000, 0x08);  // PRG mode 2: $8000 fixed to bank 0
    PP_CHECK_EQ(m->cpu_read(0x8000), 0);
    PP_CHECK_EQ(m->cpu_read(0xC000), 6);

    m->cpu_write(0x8000, 0x80);   // reset bit forces PRG mode 3
    PP_CHECK_EQ(m->cpu_read(0x8000), 6);
    PP_CHECK_EQ(m->cpu_read(0xC000), 15);

    m->cpu_write(0xE000, 1);      // one stray bit...
    m->cpu_write(0xE000, 0x80);   // ...discarded by the reset bit
    mmc1_load(*m, 0xE000, 9);
    PP_CHECK_EQ(m->cpu_read(0x8000), 9);
}

PP_TEST(mmc1_chr_4k_banks_in_both_modes) {
    auto m = build(make_image(1, 0x8000, 0x4000, 0x4000));
    mmc1_load(*m, 0x8000, 0x1C);  // separate 4 KiB CHR banks
    mmc1_load(*m, 0xA000, 2);
    mmc1_load(*m, 0xC000, 1);
    PP_CHECK_EQ(m->ppu_read(0x0000), 8);
    PP_CHECK_EQ(m->ppu_read(0x1000), 4);

    mmc1_load(*m, 0x8000, 0x0C);  // 8 KiB CHR mode: chr0 selects a pair, low bit ignored
    mmc1_load(*m, 0xA000, 2);
    PP_CHECK_EQ(m->ppu_read(0x0000), 8);
    PP_CHECK_EQ(m->ppu_read(0x1000), 12);
}

PP_TEST(mmc1_reset_restores_power_on_registers) {
    auto m = build(make_image(1, 0x40000, 0x4000, 0x2000));
    mmc1_load(*m, 0x8000, 2);
    mmc1_load(*m, 0xE000, 6);
    m->reset();
    PP_CHECK(m->mirroring() == Mirroring::SingleScreenLow);
    PP_CHECK_EQ(m->cpu_read(0x8000), 0);
    PP_CHECK_EQ(m->cpu_read(0xC000), 15);
}

PP_TEST(mmc1_and_mmc3_allocate_prg_ram_without_header_size) {
    auto a = build(make_image(1, 0x8000, 0x4000, 0x2000));
    auto b = build(make_image(4, 0x8000, 0x2000, 0x2000));
    PP_CHECK_EQ(a->prg_ram().size(), std::size_t{0x2000});
    PP_CHECK_EQ(b->prg_ram().size(), std::size_t{0x2000});
    a->cpu_write(0x6000, 0x99);
    PP_CHECK_EQ(a->cpu_read(0x6000), 0x99);
}

PP_TEST(mmc3_bank_select_follows_prg_mode) {
    auto m = build(make_image(4, 0x20000, 0x2000, 0x2000));  // 16 x 8 KiB PRG banks
    PP_CHECK_EQ(m->cpu_read(0x8000), 0);
    PP_CHECK_EQ(m->cpu_read(0xC000), 14);
    PP_CHECK_EQ(m->cpu_read(0xE000), 15);

    m->cpu_write(0x8000, 0x06);  // select R6, PRG mode 0
    m->cpu_write(0x8001, 3);
    PP_CHECK_EQ(m->cpu_read(0x8000), 3);
    PP_CHECK_EQ(m->cpu_read(0xC000), 14);

    m->cpu_write(0x8000, 0x46);  // select R6, PRG mode 1: $C000 switchable
    PP_CHECK_EQ(m->cpu_read(0x8000), 14);
    PP_CHECK_EQ(m->cpu_read(0xC000), 3);
    PP_CHECK_EQ(m->cpu_read(0xE000), 15);

    m->cpu_write(0x8000, 0x07);  // R7 always drives $A000
    m->cpu_write(0x8001, 9);
    PP_CHECK_EQ(m->cpu_read(0xA000), 9);
}

PP_TEST(mmc3_chr_banks_and_inversion) {
    auto m = build(make_image(4, 0x20000, 0x2000, 0x2000));  // 8 x 1 KiB CHR banks
    m->cpu_write(0x8000, 0x00);  // R0 = 2 KiB bank 2 (1 KiB banks 2 and 3) at $0000
    m->cpu_write(0x8001, 2);
    m->cpu_write(0x8000, 0x02);  // R2 = 1 KiB bank 5 at $1000
    m->cpu_write(0x8001, 5);
    PP_CHECK_EQ(m->ppu_read(0x0000), 2);
    PP_CHECK_EQ(m->ppu_read(0x0400), 3);
    PP_CHECK_EQ(m->ppu_read(0x1000), 5);

    m->cpu_write(0x8000, 0x80);  // CHR inversion set: the two halves swap
    PP_CHECK_EQ(m->ppu_read(0x0000), 5);
    PP_CHECK_EQ(m->ppu_read(0x1000), 2);
    PP_CHECK_EQ(m->ppu_read(0x1400), 3);
}

PP_TEST(mmc3_mirroring_and_four_screen_header) {
    auto m = build(make_image(4, 0x8000, 0x2000, 0x2000));
    m->cpu_write(0xA000, 0);
    PP_CHECK(m->mirroring() == Mirroring::Vertical);
    m->cpu_write(0xA000, 1);
    PP_CHECK(m->mirroring() == Mirroring::Horizontal);

    CartridgeImage image = make_image(4, 0x8000, 0x2000, 0x2000);
    image.mirroring = Mirroring::FourScreen;
    auto four = build(std::move(image));
    four->cpu_write(0xA000, 0);
    PP_CHECK(four->mirroring() == Mirroring::FourScreen);
}

PP_TEST(mmc3_prg_ram_write_protect_blocks_writes) {
    auto m = build(make_image(4, 0x8000, 0x2000, 0x2000));
    m->cpu_write(0x6000, 0x11);
    PP_CHECK_EQ(m->cpu_read(0x6000), 0x11);
    m->cpu_write(0xA001, 0x40);
    m->cpu_write(0x6000, 0x22);
    PP_CHECK_EQ(m->cpu_read(0x6000), 0x11);
    m->cpu_write(0xA001, 0x80);
    m->cpu_write(0x6000, 0x33);
    PP_CHECK_EQ(m->cpu_read(0x6000), 0x33);
}

PP_TEST(mmc3_irq_fires_on_fourth_a12_edge_with_latch_3) {
    auto m = build(make_image(4, 0x20000, 0x2000, 0x2000));
    mmc3_arm_irq(*m, 3);
    std::uint64_t dot = 100;
    dot = a12_rise(*m, dot);
    PP_CHECK(!m->irq_asserted());  // edge 1: reload to 3
    dot = a12_rise(*m, dot);
    PP_CHECK(!m->irq_asserted());  // 3 -> 2
    dot = a12_rise(*m, dot);
    PP_CHECK(!m->irq_asserted());  // 2 -> 1
    dot = a12_rise(*m, dot);
    PP_CHECK(m->irq_asserted());   // 1 -> 0
    m->cpu_write(0xE000, 0);       // disable and acknowledge
    PP_CHECK(!m->irq_asserted());
}

PP_TEST(mmc3_irq_ignores_a12_edges_after_fewer_than_nine_dots) {
    auto m = build(make_image(4, 0x20000, 0x2000, 0x2000));
    mmc3_arm_irq(*m, 3);
    m->ppu_address(0x1000, 0);  // start with A12 high so the first fall is timed
    std::uint64_t dot = 100;
    for (int i = 0; i < 10; ++i) {
        m->ppu_address(0x0000, dot);
        m->ppu_address(0x1000, dot + 4);  // only 4 dots low: filtered
        dot += 20;
    }
    PP_CHECK(!m->irq_asserted());
    dot = a12_rise(*m, dot);
    dot = a12_rise(*m, dot);
    dot = a12_rise(*m, dot);
    PP_CHECK(!m->irq_asserted());
    dot = a12_rise(*m, dot);
    PP_CHECK(m->irq_asserted());
}

PP_TEST(mmc3_irq_counts_edge_after_exactly_nine_dots) {
    auto m = build(make_image(4, 0x20000, 0x2000, 0x2000));
    mmc3_arm_irq(*m, 1);
    m->ppu_address(0x1000, 0);  // start with A12 high so the first fall is timed
    m->ppu_address(0x0000, 100);
    m->ppu_address(0x1000, 108);  // 8 dots: filtered
    m->ppu_address(0x0000, 120);
    m->ppu_address(0x1000, 129);  // 9 dots: counted, reload to 1
    PP_CHECK(!m->irq_asserted());
    m->ppu_address(0x0000, 140);
    m->ppu_address(0x1000, 149);  // 1 -> 0
    PP_CHECK(m->irq_asserted());
}

PP_TEST(unsupported_mapper_returns_null_with_error) {
    std::string error;
    auto m = create_mapper(make_image(5, 0x8000, 0x4000, 0x2000), error);
    PP_CHECK(m == nullptr);
    PP_CHECK(error.find('5') != std::string::npos);
}

PP_TEST(implemented_mappers_construct) {
    for (std::uint8_t id = 0; id <= 4; ++id) {
        std::string error;
        auto m = create_mapper(make_image(id, 0x8000, 0x4000, 0x2000), error);
        PP_CHECK(m != nullptr);
        PP_CHECK(error.empty());
    }
}
