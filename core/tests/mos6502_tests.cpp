#include "test_harness.hpp"

#include "pixelpop/cpu/mos6502.hpp"

#include <array>
#include <cstdint>
#include <initializer_list>

namespace {

using pixelpop::cpu::Bus;
using pixelpop::cpu::Mos6502;
using pixelpop::cpu::Mos6502Variant;
namespace status = pixelpop::cpu::status;

// 64 KiB of plain RAM with no mirroring or side effects.
class FlatBus final : public Bus {
public:
    std::uint8_t read(std::uint16_t address) override { return memory_[address]; }
    void write(std::uint16_t address, std::uint8_t value) override { memory_[address] = value; }

    void poke(std::uint16_t address, std::initializer_list<std::uint8_t> bytes) {
        std::uint16_t at = address;
        for (std::uint8_t byte : bytes) {
            memory_[at++] = byte;
        }
    }

    std::uint8_t peek(std::uint16_t address) const { return memory_[address]; }

private:
    std::array<std::uint8_t, 0x10000> memory_{};
};

// A CPU attached to fresh RAM, with PC at $0600 (the usual test program address).
struct Machine {
    FlatBus bus;
    Mos6502 cpu;

    explicit Machine(Mos6502Variant variant = Mos6502Variant::Ricoh2A03) : cpu(bus, variant) {
        cpu.registers().pc = 0x0600;
        cpu.registers().sp = 0xFD;  // A running machine, not the power-on value.
    }
};

}  // namespace

PP_TEST(reset_loads_vector_masks_interrupts_and_takes_seven_cycles) {
    Machine m;
    m.bus.poke(Mos6502::ResetVector, {0x00, 0x80});
    m.cpu.registers().sp = 0x00;  // Power-on value: reset subtracts 3.
    m.cpu.reset();
    auto& r = m.cpu.registers();
    PP_CHECK_EQ(r.pc, 0x8000);
    PP_CHECK(r.p & status::Interrupt);
    PP_CHECK_EQ(r.sp, 0xFD);  // 0x00 - 3, as nestest expects after reset
    PP_CHECK_EQ(m.cpu.cycles(), 7u);
}

PP_TEST(lda_immediate_takes_two_cycles_and_sets_zero_and_negative) {
    Machine m;
    m.bus.poke(0x0600, {0xA9, 0x00, 0xA9, 0x80});
    auto& r = m.cpu.registers();

    PP_CHECK_EQ(m.cpu.step(), 2);
    PP_CHECK_EQ(r.a, 0x00);
    PP_CHECK(r.p & status::Zero);
    PP_CHECK(!(r.p & status::Negative));

    PP_CHECK_EQ(m.cpu.step(), 2);
    PP_CHECK_EQ(r.a, 0x80);
    PP_CHECK(r.p & status::Negative);
    PP_CHECK(!(r.p & status::Zero));
}

PP_TEST(sta_absolute_writes_memory_in_four_cycles) {
    Machine m;
    m.bus.poke(0x0600, {0x8D, 0x00, 0x02});
    m.cpu.registers().a = 0x5A;
    PP_CHECK_EQ(m.cpu.step(), 4);
    PP_CHECK_EQ(m.bus.peek(0x0200), 0x5A);
}

PP_TEST(adc_binary_sets_overflow_and_carry) {
    Machine m;
    m.bus.poke(0x0600, {0x69, 0x50, 0x69, 0x60});  // ADC #$50; ADC #$60
    auto& r = m.cpu.registers();
    r.a = 0x50;

    m.cpu.step();  // $50 + $50 = $A0: signed overflow, no carry out.
    PP_CHECK_EQ(r.a, 0xA0);
    PP_CHECK(r.p & status::Overflow);
    PP_CHECK(!(r.p & status::Carry));

    m.cpu.step();  // $A0 + $60 = $100: carry out, result zero.
    PP_CHECK_EQ(r.a, 0x00);
    PP_CHECK(r.p & status::Carry);
    PP_CHECK(r.p & status::Zero);
    PP_CHECK(!(r.p & status::Overflow));
}

PP_TEST(sbc_binary_sets_borrow_and_overflow) {
    Machine m;
    m.bus.poke(0x0600, {0x38, 0xE9, 0xB0});  // SEC; SBC #$B0
    m.cpu.registers().a = 0x50;
    m.cpu.step();
    m.cpu.step();
    auto& r = m.cpu.registers();
    PP_CHECK_EQ(r.a, 0xA0);
    PP_CHECK(!(r.p & status::Carry));  // Borrow occurred.
    PP_CHECK(r.p & status::Overflow);  // +80 - (-80) overflows signed range.
}

PP_TEST(adc_decimal_adds_bcd_on_nmos_6502) {
    Machine m(Mos6502Variant::Mos6502);
    m.bus.poke(0x0600, {0xF8, 0xA9, 0x09, 0x69, 0x01});  // SED; LDA #$09; ADC #$01
    for (int i = 0; i < 3; ++i) {
        m.cpu.step();
    }
    PP_CHECK_EQ(m.cpu.registers().a, 0x10);
    PP_CHECK(!(m.cpu.registers().p & status::Carry));
}

PP_TEST(adc_decimal_is_ignored_on_ricoh_2a03) {
    Machine m(Mos6502Variant::Ricoh2A03);
    m.bus.poke(0x0600, {0xF8, 0xA9, 0x09, 0x69, 0x01});  // SED; LDA #$09; ADC #$01
    for (int i = 0; i < 3; ++i) {
        m.cpu.step();
    }
    PP_CHECK_EQ(m.cpu.registers().a, 0x0A);  // Plain binary result.
}

PP_TEST(sbc_decimal_subtracts_bcd_on_nmos_6502) {
    Machine m(Mos6502Variant::Mos6502);
    m.bus.poke(0x0600, {0xF8, 0x38, 0xA9, 0x10, 0xE9, 0x01});  // SED; SEC; LDA #$10; SBC #$01
    for (int i = 0; i < 4; ++i) {
        m.cpu.step();
    }
    PP_CHECK_EQ(m.cpu.registers().a, 0x09);
    PP_CHECK(m.cpu.registers().p & status::Carry);
}

PP_TEST(branch_costs_two_three_or_four_cycles) {
    {
        Machine m;  // Not taken.
        m.bus.poke(0x0600, {0xD0, 0x05});
        m.cpu.registers().p = static_cast<std::uint8_t>(m.cpu.registers().p | status::Zero);
        PP_CHECK_EQ(m.cpu.step(), 2);
        PP_CHECK_EQ(m.cpu.registers().pc, 0x0602);
    }
    {
        Machine m;  // Taken, same page.
        m.bus.poke(0x0600, {0xD0, 0x05});
        PP_CHECK_EQ(m.cpu.step(), 3);
        PP_CHECK_EQ(m.cpu.registers().pc, 0x0607);
    }
    {
        Machine m;  // Taken, crossing into $07xx.
        m.cpu.registers().pc = 0x06F0;
        m.bus.poke(0x06F0, {0xD0, 0x10});
        PP_CHECK_EQ(m.cpu.step(), 4);
        PP_CHECK_EQ(m.cpu.registers().pc, 0x0702);
    }
}

PP_TEST(jsr_and_rts_round_trip_with_six_cycles_each) {
    Machine m;
    m.bus.poke(0x0600, {0x20, 0x00, 0x07});  // JSR $0700
    m.bus.poke(0x0700, {0x60});              // RTS
    auto& r = m.cpu.registers();

    PP_CHECK_EQ(m.cpu.step(), 6);
    PP_CHECK_EQ(r.pc, 0x0700);
    PP_CHECK_EQ(m.bus.peek(0x01FD), 0x06);  // Return address, high byte.
    PP_CHECK_EQ(m.bus.peek(0x01FC), 0x02);  // Return address, low byte.

    PP_CHECK_EQ(m.cpu.step(), 6);
    PP_CHECK_EQ(r.pc, 0x0603);
    PP_CHECK_EQ(r.sp, 0xFD);
}

PP_TEST(pha_takes_three_cycles_and_pla_takes_four) {
    Machine m;
    m.bus.poke(0x0600, {0x48, 0x68});  // PHA; PLA
    m.cpu.registers().a = 0x42;
    PP_CHECK_EQ(m.cpu.step(), 3);
    PP_CHECK_EQ(m.bus.peek(0x01FD), 0x42);
    m.cpu.registers().a = 0x00;
    PP_CHECK_EQ(m.cpu.step(), 4);
    PP_CHECK_EQ(m.cpu.registers().a, 0x42);
}

PP_TEST(php_pushes_status_with_break_and_unused_set) {
    Machine m;
    m.bus.poke(0x0600, {0x08});
    PP_CHECK_EQ(m.cpu.step(), 3);
    PP_CHECK_EQ(m.bus.peek(0x01FD) & 0x30, 0x30);
}

PP_TEST(plp_clears_break_and_forces_unused) {
    Machine m;
    m.bus.poke(0x0600, {0x28});  // PLP
    m.bus.poke(0x01FE, {0xFF});  // Value waiting on the stack.
    PP_CHECK_EQ(m.cpu.step(), 4);
    auto& r = m.cpu.registers();
    PP_CHECK(!(r.p & status::Break));
    PP_CHECK(r.p & status::Unused);
}

PP_TEST(indexed_read_takes_extra_cycle_only_when_page_is_crossed) {
    Machine m;
    m.bus.poke(0x0600, {0xBD, 0xF0, 0x02});  // LDA $02F0,X
    m.cpu.registers().x = 0x05;
    PP_CHECK_EQ(m.cpu.step(), 4);  // $02F5: same page.

    m.cpu.registers().pc = 0x0600;
    m.cpu.registers().x = 0x20;
    PP_CHECK_EQ(m.cpu.step(), 5);  // $0310: crossed.
}

PP_TEST(indexed_store_always_takes_five_cycles) {
    Machine m;
    m.bus.poke(0x0600, {0x9D, 0xF0, 0x02});  // STA $02F0,X
    m.cpu.registers().a = 0x77;
    m.cpu.registers().x = 0x05;
    PP_CHECK_EQ(m.cpu.step(), 5);
    PP_CHECK_EQ(m.bus.peek(0x02F5), 0x77);
}

PP_TEST(indirect_y_read_takes_five_cycles_plus_page_cross) {
    Machine m;
    m.bus.poke(0x0600, {0xB1, 0x10});  // LDA ($10),Y
    m.bus.poke(0x0010, {0xF0, 0x02});  // Pointer: $02F0
    m.cpu.registers().y = 0x05;
    PP_CHECK_EQ(m.cpu.step(), 5);

    m.cpu.registers().pc = 0x0600;
    m.cpu.registers().y = 0x20;
    PP_CHECK_EQ(m.cpu.step(), 6);
}

PP_TEST(read_modify_write_absolute_takes_six_cycles) {
    Machine m;
    m.bus.poke(0x0600, {0x0E, 0x00, 0x02});  // ASL $0200
    m.bus.poke(0x0200, {0x81});
    PP_CHECK_EQ(m.cpu.step(), 6);
    PP_CHECK_EQ(m.bus.peek(0x0200), 0x02);
    PP_CHECK(m.cpu.registers().p & status::Carry);
}

PP_TEST(indirect_jump_wraps_pointer_within_page) {
    Machine m;
    m.bus.poke(0x0600, {0x6C, 0xFF, 0x10});  // JMP ($10FF)
    m.bus.poke(0x10FF, {0x34});
    m.bus.poke(0x1000, {0x12});  // High byte comes from $1000, not $1100.
    m.bus.poke(0x1100, {0x56});
    PP_CHECK_EQ(m.cpu.step(), 5);
    PP_CHECK_EQ(m.cpu.registers().pc, 0x1234);
}

PP_TEST(brk_pushes_return_address_and_status_then_jumps_through_vector) {
    Machine m;
    m.bus.poke(0x0600, {0x00, 0xEA});
    m.bus.poke(Mos6502::IrqVector, {0x00, 0x90});
    PP_CHECK_EQ(m.cpu.step(), 7);

    auto& r = m.cpu.registers();
    PP_CHECK_EQ(r.pc, 0x9000);
    PP_CHECK_EQ(m.bus.peek(0x01FD), 0x06);  // BRK + 2, high byte.
    PP_CHECK_EQ(m.bus.peek(0x01FC), 0x02);  // BRK + 2, low byte.
    PP_CHECK(m.bus.peek(0x01FB) & status::Break);
    PP_CHECK(r.p & status::Interrupt);
}

PP_TEST(nmi_is_serviced_with_break_clear_and_seven_cycles) {
    Machine m;
    m.bus.poke(0x0600, {0xEA});
    m.bus.poke(Mos6502::NmiVector, {0x00, 0xA0});
    m.cpu.request_nmi();

    PP_CHECK_EQ(m.cpu.step(), 7);
    PP_CHECK_EQ(m.cpu.registers().pc, 0xA000);
    PP_CHECK_EQ(m.bus.peek(0x01FD), 0x06);  // Interrupted PC, not advanced.
    PP_CHECK_EQ(m.bus.peek(0x01FC), 0x00);
    PP_CHECK(!(m.bus.peek(0x01FB) & status::Break));
    PP_CHECK(m.bus.peek(0x01FB) & status::Unused);
}

PP_TEST(irq_waits_until_interrupts_are_enabled) {
    Machine m;
    m.bus.poke(0x0600, {0xEA, 0x58, 0xEA});  // NOP; CLI; NOP
    m.bus.poke(Mos6502::IrqVector, {0x00, 0xB0});
    m.cpu.set_irq_line(true);

    PP_CHECK_EQ(m.cpu.step(), 2);  // I is set at reset, so the IRQ is masked.
    PP_CHECK_EQ(m.cpu.step(), 2);  // CLI.
    PP_CHECK_EQ(m.cpu.step(), 7);  // Now the IRQ is taken.
    PP_CHECK_EQ(m.cpu.registers().pc, 0xB000);
}

PP_TEST(kil_jams_the_cpu_until_reset) {
    Machine m;
    m.bus.poke(0x0600, {0x02});
    PP_CHECK_EQ(m.cpu.step(), 1);
    PP_CHECK(m.cpu.jammed());
    PP_CHECK_EQ(m.cpu.step(), 0);
}

PP_TEST(unofficial_lax_loads_a_and_x) {
    Machine m;
    m.bus.poke(0x0600, {0xA7, 0x10});  // LAX $10
    m.bus.poke(0x0010, {0x80});
    PP_CHECK_EQ(m.cpu.step(), 3);
    auto& r = m.cpu.registers();
    PP_CHECK_EQ(r.a, 0x80);
    PP_CHECK_EQ(r.x, 0x80);
    PP_CHECK(r.p & status::Negative);
}

PP_TEST(unofficial_slo_shifts_memory_then_ors_into_a) {
    Machine m;
    m.bus.poke(0x0600, {0x0F, 0x00, 0x02});  // SLO $0200
    m.bus.poke(0x0200, {0x40});
    m.cpu.registers().a = 0x01;
    PP_CHECK_EQ(m.cpu.step(), 6);
    auto& r = m.cpu.registers();
    PP_CHECK_EQ(m.bus.peek(0x0200), 0x80);
    PP_CHECK_EQ(r.a, 0x81);
    PP_CHECK(!(r.p & status::Carry));
    PP_CHECK(r.p & status::Negative);
}

PP_TEST(only_the_unstable_opcodes_are_unsupported) {
    // Not emulated on purpose: XAA and LXA, which depend on a chip-specific
    // constant. Every other opcode, official or unofficial, must run.
    const std::array<std::uint8_t, 2> unstable = {0x8B, 0xAB};
    int mismatches = 0;
    for (unsigned op = 0; op < 256; ++op) {
        Machine m;
        m.bus.poke(0x0600, {static_cast<std::uint8_t>(op), 0x10, 0x02});
        m.cpu.step();

        bool expected = false;
        for (std::uint8_t value : unstable) {
            expected = expected || value == op;
        }
        if (m.cpu.unsupported_opcode_hit() != expected) {
            ++mismatches;
            std::fprintf(stderr, "  opcode $%02X: unsupported=%d expected=%d\n", op,
                         m.cpu.unsupported_opcode_hit() ? 1 : 0, expected ? 1 : 0);
        }
    }
    PP_CHECK_EQ(mismatches, 0);
}

PP_TEST(shy_without_page_cross_stores_y_masked_by_high_byte_plus_one) {
    Machine m;
    m.bus.poke(0x0600, {0x9C, 0x00, 0x02});  // SHY $0200,X
    m.cpu.registers().x = 0x01;
    m.cpu.registers().y = 0x3F;
    PP_CHECK_EQ(m.cpu.step(), 5);
    PP_CHECK_EQ(m.bus.peek(0x0201), 0x03);  // 0x3F & (0x02 + 1)
}

PP_TEST(shy_on_page_cross_moves_the_store_to_the_masked_high_byte) {
    Machine m;
    m.bus.poke(0x0600, {0x9C, 0xF0, 0x05});  // SHY $05F0,X, crossing into page $06
    m.bus.poke(0x0010, {0xAB});
    m.bus.poke(0x0610, {0xCD});
    m.cpu.registers().x = 0x20;
    m.cpu.registers().y = 0x00;
    PP_CHECK_EQ(m.cpu.step(), 5);
    PP_CHECK_EQ(m.bus.peek(0x0010), 0x00);  // Value 0 is written to the zero page.
    PP_CHECK_EQ(m.bus.peek(0x0610), 0xCD);  // The intended target is left alone.
}
