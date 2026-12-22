#pragma once

#include <cstdint>

namespace pixelpop::cpu {

// Memory the CPU talks to. Every CPU cycle performs exactly one bus access,
// including the dummy reads and writes that real chips make while an
// instruction runs. A system can therefore advance its video, audio and timers
// from inside read() and write() and stay in step with the CPU.
class Bus {
public:
    Bus() = default;
    Bus(const Bus&) = delete;
    Bus& operator=(const Bus&) = delete;
    virtual ~Bus() = default;

    virtual std::uint8_t read(std::uint16_t address) = 0;
    virtual void write(std::uint16_t address, std::uint8_t value) = 0;
};

enum class Mos6502Variant : std::uint8_t {
    Mos6502,    // Original NMOS 6502: ADC and SBC honour the decimal flag.
    Ricoh2A03,  // NES/Famicom CPU: the decimal flag exists but is ignored.
};

namespace status {
inline constexpr std::uint8_t Carry = 0x01;
inline constexpr std::uint8_t Zero = 0x02;
inline constexpr std::uint8_t Interrupt = 0x04;
inline constexpr std::uint8_t Decimal = 0x08;
inline constexpr std::uint8_t Break = 0x10;
inline constexpr std::uint8_t Unused = 0x20;
inline constexpr std::uint8_t Overflow = 0x40;
inline constexpr std::uint8_t Negative = 0x80;
}  // namespace status

struct Registers {
    std::uint16_t pc = 0;
    std::uint8_t a = 0;
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    // Power-on S is undefined on the chip. Reset subtracts 3, so starting from
    // 0 gives the 0xFD that nestest and most NES software expect after reset.
    std::uint8_t sp = 0x00;
    std::uint8_t p = status::Interrupt | status::Unused;
};

class Mos6502 {
public:
    static constexpr std::uint16_t NmiVector = 0xFFFA;
    static constexpr std::uint16_t ResetVector = 0xFFFC;
    static constexpr std::uint16_t IrqVector = 0xFFFE;

    explicit Mos6502(Bus& bus, Mos6502Variant variant = Mos6502Variant::Ricoh2A03);

    // Reset sequence, 7 cycles. Loads PC from the reset vector and sets I.
    void reset();

    // Runs one instruction, or services one pending interrupt, and returns the
    // number of cycles used. A jammed CPU (after a KIL opcode) returns 0 until
    // reset() is called.
    int step();

    // NMI is edge-triggered: call once per falling edge. It is serviced at the
    // next step(), even when the I flag is set.
    void request_nmi();

    // IRQ is level-triggered: keep it asserted until the device releases it.
    // It is only taken while the I flag is clear.
    void set_irq_line(bool asserted);

    Registers& registers() { return regs_; }
    const Registers& registers() const { return regs_; }
    std::uint64_t cycles() const { return cycles_; }
    bool jammed() const { return jammed_; }

    // Set when the CPU met an opcode that is not emulated yet. Those opcodes
    // run as a 2-cycle no-op so the rest of the system keeps going.
    bool unsupported_opcode_hit() const { return unsupported_hit_; }
    std::uint8_t last_unsupported_opcode() const { return last_unsupported_; }

private:
    enum class AddressMode : std::uint8_t {
        Implied,
        Accumulator,
        Immediate,
        ZeroPage,
        ZeroPageX,
        ZeroPageY,
        Absolute,
        AbsoluteX,
        AbsoluteY,
        IndirectX,
        IndirectY,
    };

    // Says what an instruction does with its operand. Stores and
    // read-modify-write instructions always perform the extra "fix-up" read on
    // indexed addressing. Plain reads only do it when a page is crossed.
    enum class Access : std::uint8_t { Read, Write, ReadModifyWrite };

    enum class Alu : std::uint8_t { And, Ora, Eor, Adc, Sbc, Cmp };

    enum class Rmw : std::uint8_t {
        Asl,
        Lsr,
        Rol,
        Ror,
        Inc,
        Dec,
        // Unofficial combined instructions used by NES software.
        Slo,
        Rla,
        Sre,
        Rra,
        Dcp,
        Isc,
    };

    std::uint8_t read(std::uint16_t address);
    void write(std::uint16_t address, std::uint8_t value);
    std::uint8_t fetch();
    std::uint16_t fetch_word();
    std::uint16_t read_word(std::uint16_t address);
    void idle_cycle();

    std::uint16_t effective_address(AddressMode mode, Access access);
    std::uint16_t indexed_absolute(std::uint8_t index, Access access);
    std::uint8_t read_operand(AddressMode mode);

    void push(std::uint8_t value);
    std::uint8_t pull();
    bool flag(std::uint8_t mask) const { return (regs_.p & mask) != 0; }
    void set_flag(std::uint8_t mask, bool on);
    void set_zn(std::uint8_t value);

    void execute();
    void push_frame_and_vector(bool break_flag, std::uint16_t vector);
    void branch(bool condition);

    void load(std::uint8_t& reg, AddressMode mode);
    void store(std::uint8_t value, AddressMode mode);
    void store_high_masked(std::uint16_t base, std::uint8_t index, std::uint8_t source);
    void transfer(std::uint8_t& destination, std::uint8_t source);
    void adjust(std::uint8_t& reg, int delta);
    void alu(Alu op, AddressMode mode);
    void bit_test(AddressMode mode);
    void compare(std::uint8_t reg, std::uint8_t operand);
    void read_modify_write(AddressMode mode, Rmw kind);
    std::uint8_t apply_rmw(Rmw kind, std::uint8_t value);
    std::uint8_t shift_left(std::uint8_t value);
    std::uint8_t shift_right(std::uint8_t value);
    std::uint8_t rotate_left(std::uint8_t value);
    std::uint8_t rotate_right(std::uint8_t value);

    void add_with_carry(std::uint8_t operand);
    void subtract_with_carry(std::uint8_t operand);
    void add_binary(std::uint8_t operand);
    void add_decimal(std::uint8_t operand);
    void subtract_decimal(std::uint8_t operand);

    Bus& bus_;
    Mos6502Variant variant_;
    Registers regs_{};
    std::uint64_t cycles_ = 0;
    bool nmi_pending_ = false;
    bool irq_line_ = false;
    bool jammed_ = false;
    bool unsupported_hit_ = false;
    std::uint8_t last_unsupported_ = 0;
};

}  // namespace pixelpop::cpu
