#include "pixelpop/cpu/mos6502.hpp"

namespace pixelpop::cpu {

namespace {

constexpr std::uint16_t StackBase = 0x0100;

// Two's-complement value of a byte, used by the NMOS decimal overflow rule.
int to_signed(std::uint8_t value) {
    return value >= 0x80 ? static_cast<int>(value) - 256 : static_cast<int>(value);
}

}  // namespace

Mos6502::Mos6502(Bus& bus, Mos6502Variant variant) : bus_(bus), variant_(variant) {}

void Mos6502::reset() {
    // The real chip spends 7 cycles here: 5 dummy stack reads, then the vector.
    for (int i = 0; i < 5; ++i) {
        read(static_cast<std::uint16_t>(StackBase | regs_.sp));
    }
    regs_.sp = static_cast<std::uint8_t>(regs_.sp - 3);
    set_flag(status::Interrupt, true);
    regs_.pc = read_word(ResetVector);
    jammed_ = false;
    nmi_pending_ = false;
}

int Mos6502::step() {
    if (jammed_) {
        return 0;
    }

    const std::uint64_t start = cycles_;
    if (nmi_pending_) {
        nmi_pending_ = false;
        idle_cycle();
        idle_cycle();
        push_frame_and_vector(false, NmiVector);
    } else if (irq_line_ && !flag(status::Interrupt)) {
        idle_cycle();
        idle_cycle();
        push_frame_and_vector(false, IrqVector);
    } else {
        execute();
    }
    return static_cast<int>(cycles_ - start);
}

void Mos6502::request_nmi() {
    nmi_pending_ = true;
}

void Mos6502::set_irq_line(bool asserted) {
    irq_line_ = asserted;
}

// ---- Bus access -------------------------------------------------------------

std::uint8_t Mos6502::read(std::uint16_t address) {
    ++cycles_;
    return bus_.read(address);
}

void Mos6502::write(std::uint16_t address, std::uint8_t value) {
    ++cycles_;
    bus_.write(address, value);
}

std::uint8_t Mos6502::fetch() {
    return read(regs_.pc++);
}

std::uint16_t Mos6502::fetch_word() {
    const std::uint8_t lo = fetch();
    const std::uint8_t hi = fetch();
    return static_cast<std::uint16_t>(hi << 8 | lo);
}

std::uint16_t Mos6502::read_word(std::uint16_t address) {
    const std::uint8_t lo = read(address);
    const std::uint8_t hi = read(static_cast<std::uint16_t>(address + 1));
    return static_cast<std::uint16_t>(hi << 8 | lo);
}

void Mos6502::idle_cycle() {
    // Real chips re-read the byte after the opcode during implied instructions.
    read(regs_.pc);
}

void Mos6502::push(std::uint8_t value) {
    write(static_cast<std::uint16_t>(StackBase | regs_.sp), value);
    regs_.sp = static_cast<std::uint8_t>(regs_.sp - 1);
}

std::uint8_t Mos6502::pull() {
    regs_.sp = static_cast<std::uint8_t>(regs_.sp + 1);
    return read(static_cast<std::uint16_t>(StackBase | regs_.sp));
}

void Mos6502::set_flag(std::uint8_t mask, bool on) {
    if (on) {
        regs_.p = static_cast<std::uint8_t>(regs_.p | mask);
    } else {
        regs_.p = static_cast<std::uint8_t>(regs_.p & ~mask);
    }
}

void Mos6502::set_zn(std::uint8_t value) {
    set_flag(status::Zero, value == 0);
    set_flag(status::Negative, (value & 0x80) != 0);
}

// ---- Addressing -------------------------------------------------------------

std::uint16_t Mos6502::effective_address(AddressMode mode, Access access) {
    switch (mode) {
        case AddressMode::ZeroPage:
            return fetch();

        case AddressMode::ZeroPageX:
        case AddressMode::ZeroPageY: {
            const std::uint8_t base = fetch();
            read(base);  // Dummy read at the base address while the index is added.
            const std::uint8_t index = mode == AddressMode::ZeroPageX ? regs_.x : regs_.y;
            return static_cast<std::uint8_t>(base + index);
        }

        case AddressMode::Absolute:
            return fetch_word();

        case AddressMode::AbsoluteX:
            return indexed_absolute(regs_.x, access);

        case AddressMode::AbsoluteY:
            return indexed_absolute(regs_.y, access);

        case AddressMode::IndirectX: {
            const std::uint8_t base = fetch();
            read(base);
            const auto pointer = static_cast<std::uint8_t>(base + regs_.x);
            const std::uint8_t lo = read(pointer);
            const std::uint8_t hi = read(static_cast<std::uint8_t>(pointer + 1));
            return static_cast<std::uint16_t>(hi << 8 | lo);
        }

        case AddressMode::IndirectY: {
            const std::uint8_t base = fetch();
            const std::uint8_t lo = read(base);
            const std::uint8_t hi = read(static_cast<std::uint8_t>(base + 1));
            const auto pointed = static_cast<std::uint16_t>(hi << 8 | lo);
            const auto address = static_cast<std::uint16_t>(pointed + regs_.y);
            const bool crossed = (pointed & 0xFF00) != (address & 0xFF00);
            if (access != Access::Read || crossed) {
                read(static_cast<std::uint16_t>((pointed & 0xFF00) | (address & 0x00FF)));
            }
            return address;
        }

        default:
            return 0;  // Implied, accumulator and immediate modes have no address.
    }
}

std::uint16_t Mos6502::indexed_absolute(std::uint8_t index, Access access) {
    const std::uint16_t base = fetch_word();
    const auto address = static_cast<std::uint16_t>(base + index);
    const bool crossed = (base & 0xFF00) != (address & 0xFF00);
    if (access != Access::Read || crossed) {
        // Dummy read at the uncorrected address, before the high byte is fixed up.
        read(static_cast<std::uint16_t>((base & 0xFF00) | (address & 0x00FF)));
    }
    return address;
}

std::uint8_t Mos6502::read_operand(AddressMode mode) {
    if (mode == AddressMode::Immediate) {
        return fetch();
    }
    return read(effective_address(mode, Access::Read));
}

// ---- Instruction helpers ----------------------------------------------------

void Mos6502::load(std::uint8_t& reg, AddressMode mode) {
    reg = read_operand(mode);
    set_zn(reg);
}

void Mos6502::store(std::uint8_t value, AddressMode mode) {
    write(effective_address(mode, Access::Write), value);
}

void Mos6502::store_high_masked(std::uint16_t base, std::uint8_t index, std::uint8_t source) {
    const auto high = static_cast<std::uint8_t>(base >> 8);
    const auto value = static_cast<std::uint8_t>(source & static_cast<std::uint8_t>(high + 1));
    const auto target = static_cast<std::uint16_t>(base + index);
    const bool crossed = (target & 0xFF00) != (base & 0xFF00);
    // Like other indexed writes, the chip first reads from the address before
    // the carry is applied.
    read(static_cast<std::uint16_t>((base & 0xFF00) | (target & 0x00FF)));
    const std::uint16_t address =
        crossed ? static_cast<std::uint16_t>((value << 8) | (target & 0x00FF)) : target;
    write(address, value);
}

void Mos6502::transfer(std::uint8_t& destination, std::uint8_t source) {
    idle_cycle();
    destination = source;
    set_zn(destination);
}

void Mos6502::adjust(std::uint8_t& reg, int delta) {
    idle_cycle();
    reg = static_cast<std::uint8_t>(reg + delta);
    set_zn(reg);
}

void Mos6502::alu(Alu op, AddressMode mode) {
    const std::uint8_t operand = read_operand(mode);
    switch (op) {
        case Alu::And:
            regs_.a &= operand;
            set_zn(regs_.a);
            break;
        case Alu::Ora:
            regs_.a |= operand;
            set_zn(regs_.a);
            break;
        case Alu::Eor:
            regs_.a ^= operand;
            set_zn(regs_.a);
            break;
        case Alu::Adc:
            add_with_carry(operand);
            break;
        case Alu::Sbc:
            subtract_with_carry(operand);
            break;
        case Alu::Cmp:
            compare(regs_.a, operand);
            break;
    }
}

void Mos6502::bit_test(AddressMode mode) {
    const std::uint8_t operand = read_operand(mode);
    set_flag(status::Zero, (regs_.a & operand) == 0);
    set_flag(status::Overflow, (operand & 0x40) != 0);
    set_flag(status::Negative, (operand & 0x80) != 0);
}

void Mos6502::compare(std::uint8_t reg, std::uint8_t operand) {
    set_flag(status::Carry, reg >= operand);
    set_zn(static_cast<std::uint8_t>(reg - operand));
}

void Mos6502::read_modify_write(AddressMode mode, Rmw kind) {
    if (mode == AddressMode::Accumulator) {
        idle_cycle();
        regs_.a = apply_rmw(kind, regs_.a);
        return;
    }

    const std::uint16_t address = effective_address(mode, Access::ReadModifyWrite);
    const std::uint8_t original = read(address);
    write(address, original);  // The chip writes the unmodified value back first.
    write(address, apply_rmw(kind, original));
}

std::uint8_t Mos6502::apply_rmw(Rmw kind, std::uint8_t value) {
    switch (kind) {
        case Rmw::Asl:
            return shift_left(value);
        case Rmw::Lsr:
            return shift_right(value);
        case Rmw::Rol:
            return rotate_left(value);
        case Rmw::Ror:
            return rotate_right(value);
        case Rmw::Inc: {
            const auto result = static_cast<std::uint8_t>(value + 1);
            set_zn(result);
            return result;
        }
        case Rmw::Dec: {
            const auto result = static_cast<std::uint8_t>(value - 1);
            set_zn(result);
            return result;
        }
        case Rmw::Slo: {
            const std::uint8_t result = shift_left(value);
            regs_.a |= result;
            set_zn(regs_.a);
            return result;
        }
        case Rmw::Rla: {
            const std::uint8_t result = rotate_left(value);
            regs_.a &= result;
            set_zn(regs_.a);
            return result;
        }
        case Rmw::Sre: {
            const std::uint8_t result = shift_right(value);
            regs_.a ^= result;
            set_zn(regs_.a);
            return result;
        }
        case Rmw::Rra: {
            const std::uint8_t result = rotate_right(value);
            add_with_carry(result);  // Uses the carry the rotate just produced.
            return result;
        }
        case Rmw::Dcp: {
            const auto result = static_cast<std::uint8_t>(value - 1);
            compare(regs_.a, result);
            return result;
        }
        case Rmw::Isc: {
            const auto result = static_cast<std::uint8_t>(value + 1);
            subtract_with_carry(result);
            return result;
        }
    }
    return value;
}

std::uint8_t Mos6502::shift_left(std::uint8_t value) {
    set_flag(status::Carry, (value & 0x80) != 0);
    const auto result = static_cast<std::uint8_t>(value << 1);
    set_zn(result);
    return result;
}

std::uint8_t Mos6502::shift_right(std::uint8_t value) {
    set_flag(status::Carry, (value & 0x01) != 0);
    const auto result = static_cast<std::uint8_t>(value >> 1);
    set_zn(result);
    return result;
}

std::uint8_t Mos6502::rotate_left(std::uint8_t value) {
    const std::uint8_t carry_in = flag(status::Carry) ? 1 : 0;
    set_flag(status::Carry, (value & 0x80) != 0);
    const auto result = static_cast<std::uint8_t>((value << 1) | carry_in);
    set_zn(result);
    return result;
}

std::uint8_t Mos6502::rotate_right(std::uint8_t value) {
    const std::uint8_t carry_in = flag(status::Carry) ? 0x80 : 0;
    set_flag(status::Carry, (value & 0x01) != 0);
    const auto result = static_cast<std::uint8_t>((value >> 1) | carry_in);
    set_zn(result);
    return result;
}

// ---- Arithmetic -------------------------------------------------------------

void Mos6502::add_with_carry(std::uint8_t operand) {
    if (variant_ == Mos6502Variant::Mos6502 && flag(status::Decimal)) {
        add_decimal(operand);
    } else {
        add_binary(operand);
    }
}

void Mos6502::subtract_with_carry(std::uint8_t operand) {
    if (variant_ == Mos6502Variant::Mos6502 && flag(status::Decimal)) {
        subtract_decimal(operand);
    } else {
        add_binary(static_cast<std::uint8_t>(operand ^ 0xFF));  // A - M - !C == A + ~M + C
    }
}

void Mos6502::add_binary(std::uint8_t operand) {
    const unsigned a = regs_.a;
    const unsigned sum = a + operand + (flag(status::Carry) ? 1u : 0u);
    const auto result = static_cast<std::uint8_t>(sum);
    set_flag(status::Carry, sum > 0xFF);
    set_flag(status::Overflow, ((a ^ result) & (operand ^ result) & 0x80) != 0);
    regs_.a = result;
    set_zn(result);
}

// NMOS decimal addition, following the behaviour documented by Bruce Clark.
// Z comes from the binary sum. N and V come from the intermediate value
// before the high-nibble correction. C comes from the corrected result.
void Mos6502::add_decimal(std::uint8_t operand) {
    const unsigned a = regs_.a;
    const unsigned carry_in = flag(status::Carry) ? 1u : 0u;

    const unsigned binary = a + operand + carry_in;
    set_flag(status::Zero, (binary & 0xFF) == 0);

    unsigned low = (a & 0x0F) + (operand & 0x0F) + carry_in;
    if (low >= 0x0A) {
        low = ((low + 0x06) & 0x0F) + 0x10;
    }

    unsigned intermediate = (a & 0xF0) + (operand & 0xF0) + low;
    set_flag(status::Negative, (intermediate & 0x80) != 0);

    const int signed_sum = to_signed(static_cast<std::uint8_t>(a & 0xF0)) +
                           to_signed(static_cast<std::uint8_t>(operand & 0xF0)) +
                           static_cast<int>(low);
    set_flag(status::Overflow, signed_sum < -128 || signed_sum > 127);

    if (intermediate >= 0xA0) {
        intermediate += 0x60;
    }
    set_flag(status::Carry, intermediate >= 0x100);
    regs_.a = static_cast<std::uint8_t>(intermediate & 0xFF);
}

// NMOS decimal subtraction. N, V, Z and C come from the binary subtraction,
// as on real NMOS parts. Only the accumulator value uses the BCD correction.
void Mos6502::subtract_decimal(std::uint8_t operand) {
    const int a = regs_.a;
    const int borrow = flag(status::Carry) ? 0 : 1;

    const int binary = a - operand - borrow;
    const auto binary8 = static_cast<std::uint8_t>(binary & 0xFF);
    set_flag(status::Carry, binary >= 0);
    set_flag(status::Overflow, ((regs_.a ^ operand) & (regs_.a ^ binary8) & 0x80) != 0);
    set_zn(binary8);

    int low = (a & 0x0F) - (operand & 0x0F) - borrow;
    int high = (a & 0xF0) - (operand & 0xF0);
    if (low < 0) {
        low = ((low - 0x06) & 0x0F) - 0x10;
    }
    int result = high + low;
    if (result < 0) {
        result -= 0x60;
    }
    regs_.a = static_cast<std::uint8_t>(result & 0xFF);
}

// ---- Control flow -----------------------------------------------------------

void Mos6502::branch(bool condition) {
    const auto offset = static_cast<std::int8_t>(fetch());
    if (!condition) {
        return;
    }

    read(regs_.pc);  // Taken branch: one extra cycle.
    const auto target = static_cast<std::uint16_t>(regs_.pc + offset);
    if ((target & 0xFF00) != (regs_.pc & 0xFF00)) {
        // Page crossed: one more cycle, with the high byte not yet fixed up.
        read(static_cast<std::uint16_t>((regs_.pc & 0xFF00) | (target & 0x00FF)));
    }
    regs_.pc = target;
}

void Mos6502::push_frame_and_vector(bool break_flag, std::uint16_t vector) {
    push(static_cast<std::uint8_t>(regs_.pc >> 8));
    push(static_cast<std::uint8_t>(regs_.pc & 0xFF));
    const auto status_byte = static_cast<std::uint8_t>(
        (regs_.p & ~status::Break) | status::Unused | (break_flag ? status::Break : 0));
    push(status_byte);
    set_flag(status::Interrupt, true);
    regs_.pc = read_word(vector);
}

// ---- Opcode dispatch --------------------------------------------------------

void Mos6502::execute() {
    using M = AddressMode;
    using A = Alu;
    using R = Rmw;

    const std::uint8_t opcode = fetch();
    switch (opcode) {
        // Loads
        case 0xA9: load(regs_.a, M::Immediate); break;
        case 0xA5: load(regs_.a, M::ZeroPage); break;
        case 0xB5: load(regs_.a, M::ZeroPageX); break;
        case 0xAD: load(regs_.a, M::Absolute); break;
        case 0xBD: load(regs_.a, M::AbsoluteX); break;
        case 0xB9: load(regs_.a, M::AbsoluteY); break;
        case 0xA1: load(regs_.a, M::IndirectX); break;
        case 0xB1: load(regs_.a, M::IndirectY); break;
        case 0xA2: load(regs_.x, M::Immediate); break;
        case 0xA6: load(regs_.x, M::ZeroPage); break;
        case 0xB6: load(regs_.x, M::ZeroPageY); break;
        case 0xAE: load(regs_.x, M::Absolute); break;
        case 0xBE: load(regs_.x, M::AbsoluteY); break;
        case 0xA0: load(regs_.y, M::Immediate); break;
        case 0xA4: load(regs_.y, M::ZeroPage); break;
        case 0xB4: load(regs_.y, M::ZeroPageX); break;
        case 0xAC: load(regs_.y, M::Absolute); break;
        case 0xBC: load(regs_.y, M::AbsoluteX); break;

        // Stores
        case 0x85: store(regs_.a, M::ZeroPage); break;
        case 0x95: store(regs_.a, M::ZeroPageX); break;
        case 0x8D: store(regs_.a, M::Absolute); break;
        case 0x9D: store(regs_.a, M::AbsoluteX); break;
        case 0x99: store(regs_.a, M::AbsoluteY); break;
        case 0x81: store(regs_.a, M::IndirectX); break;
        case 0x91: store(regs_.a, M::IndirectY); break;
        case 0x86: store(regs_.x, M::ZeroPage); break;
        case 0x96: store(regs_.x, M::ZeroPageY); break;
        case 0x8E: store(regs_.x, M::Absolute); break;
        case 0x84: store(regs_.y, M::ZeroPage); break;
        case 0x94: store(regs_.y, M::ZeroPageX); break;
        case 0x8C: store(regs_.y, M::Absolute); break;

        // Arithmetic and logic
        case 0x69: alu(A::Adc, M::Immediate); break;
        case 0x65: alu(A::Adc, M::ZeroPage); break;
        case 0x75: alu(A::Adc, M::ZeroPageX); break;
        case 0x6D: alu(A::Adc, M::Absolute); break;
        case 0x7D: alu(A::Adc, M::AbsoluteX); break;
        case 0x79: alu(A::Adc, M::AbsoluteY); break;
        case 0x61: alu(A::Adc, M::IndirectX); break;
        case 0x71: alu(A::Adc, M::IndirectY); break;

        case 0xE9: alu(A::Sbc, M::Immediate); break;
        case 0xE5: alu(A::Sbc, M::ZeroPage); break;
        case 0xF5: alu(A::Sbc, M::ZeroPageX); break;
        case 0xED: alu(A::Sbc, M::Absolute); break;
        case 0xFD: alu(A::Sbc, M::AbsoluteX); break;
        case 0xF9: alu(A::Sbc, M::AbsoluteY); break;
        case 0xE1: alu(A::Sbc, M::IndirectX); break;
        case 0xF1: alu(A::Sbc, M::IndirectY); break;

        case 0x29: alu(A::And, M::Immediate); break;
        case 0x25: alu(A::And, M::ZeroPage); break;
        case 0x35: alu(A::And, M::ZeroPageX); break;
        case 0x2D: alu(A::And, M::Absolute); break;
        case 0x3D: alu(A::And, M::AbsoluteX); break;
        case 0x39: alu(A::And, M::AbsoluteY); break;
        case 0x21: alu(A::And, M::IndirectX); break;
        case 0x31: alu(A::And, M::IndirectY); break;

        case 0x09: alu(A::Ora, M::Immediate); break;
        case 0x05: alu(A::Ora, M::ZeroPage); break;
        case 0x15: alu(A::Ora, M::ZeroPageX); break;
        case 0x0D: alu(A::Ora, M::Absolute); break;
        case 0x1D: alu(A::Ora, M::AbsoluteX); break;
        case 0x19: alu(A::Ora, M::AbsoluteY); break;
        case 0x01: alu(A::Ora, M::IndirectX); break;
        case 0x11: alu(A::Ora, M::IndirectY); break;

        case 0x49: alu(A::Eor, M::Immediate); break;
        case 0x45: alu(A::Eor, M::ZeroPage); break;
        case 0x55: alu(A::Eor, M::ZeroPageX); break;
        case 0x4D: alu(A::Eor, M::Absolute); break;
        case 0x5D: alu(A::Eor, M::AbsoluteX); break;
        case 0x59: alu(A::Eor, M::AbsoluteY); break;
        case 0x41: alu(A::Eor, M::IndirectX); break;
        case 0x51: alu(A::Eor, M::IndirectY); break;

        case 0xC9: alu(A::Cmp, M::Immediate); break;
        case 0xC5: alu(A::Cmp, M::ZeroPage); break;
        case 0xD5: alu(A::Cmp, M::ZeroPageX); break;
        case 0xCD: alu(A::Cmp, M::Absolute); break;
        case 0xDD: alu(A::Cmp, M::AbsoluteX); break;
        case 0xD9: alu(A::Cmp, M::AbsoluteY); break;
        case 0xC1: alu(A::Cmp, M::IndirectX); break;
        case 0xD1: alu(A::Cmp, M::IndirectY); break;

        case 0xE0: compare(regs_.x, read_operand(M::Immediate)); break;
        case 0xE4: compare(regs_.x, read_operand(M::ZeroPage)); break;
        case 0xEC: compare(regs_.x, read_operand(M::Absolute)); break;
        case 0xC0: compare(regs_.y, read_operand(M::Immediate)); break;
        case 0xC4: compare(regs_.y, read_operand(M::ZeroPage)); break;
        case 0xCC: compare(regs_.y, read_operand(M::Absolute)); break;

        case 0x24: bit_test(M::ZeroPage); break;
        case 0x2C: bit_test(M::Absolute); break;

        // Shifts, rotates, increments and decrements
        case 0x0A: read_modify_write(M::Accumulator, R::Asl); break;
        case 0x06: read_modify_write(M::ZeroPage, R::Asl); break;
        case 0x16: read_modify_write(M::ZeroPageX, R::Asl); break;
        case 0x0E: read_modify_write(M::Absolute, R::Asl); break;
        case 0x1E: read_modify_write(M::AbsoluteX, R::Asl); break;

        case 0x4A: read_modify_write(M::Accumulator, R::Lsr); break;
        case 0x46: read_modify_write(M::ZeroPage, R::Lsr); break;
        case 0x56: read_modify_write(M::ZeroPageX, R::Lsr); break;
        case 0x4E: read_modify_write(M::Absolute, R::Lsr); break;
        case 0x5E: read_modify_write(M::AbsoluteX, R::Lsr); break;

        case 0x2A: read_modify_write(M::Accumulator, R::Rol); break;
        case 0x26: read_modify_write(M::ZeroPage, R::Rol); break;
        case 0x36: read_modify_write(M::ZeroPageX, R::Rol); break;
        case 0x2E: read_modify_write(M::Absolute, R::Rol); break;
        case 0x3E: read_modify_write(M::AbsoluteX, R::Rol); break;

        case 0x6A: read_modify_write(M::Accumulator, R::Ror); break;
        case 0x66: read_modify_write(M::ZeroPage, R::Ror); break;
        case 0x76: read_modify_write(M::ZeroPageX, R::Ror); break;
        case 0x6E: read_modify_write(M::Absolute, R::Ror); break;
        case 0x7E: read_modify_write(M::AbsoluteX, R::Ror); break;

        case 0xE6: read_modify_write(M::ZeroPage, R::Inc); break;
        case 0xF6: read_modify_write(M::ZeroPageX, R::Inc); break;
        case 0xEE: read_modify_write(M::Absolute, R::Inc); break;
        case 0xFE: read_modify_write(M::AbsoluteX, R::Inc); break;

        case 0xC6: read_modify_write(M::ZeroPage, R::Dec); break;
        case 0xD6: read_modify_write(M::ZeroPageX, R::Dec); break;
        case 0xCE: read_modify_write(M::Absolute, R::Dec); break;
        case 0xDE: read_modify_write(M::AbsoluteX, R::Dec); break;

        case 0xE8: adjust(regs_.x, +1); break;
        case 0xC8: adjust(regs_.y, +1); break;
        case 0xCA: adjust(regs_.x, -1); break;
        case 0x88: adjust(regs_.y, -1); break;

        // Register transfers
        case 0xAA: transfer(regs_.x, regs_.a); break;
        case 0xA8: transfer(regs_.y, regs_.a); break;
        case 0x8A: transfer(regs_.a, regs_.x); break;
        case 0x98: transfer(regs_.a, regs_.y); break;
        case 0xBA: transfer(regs_.x, regs_.sp); break;
        case 0x9A: idle_cycle(); regs_.sp = regs_.x; break;  // TXS does not set flags.

        // Flag operations
        case 0x18: idle_cycle(); set_flag(status::Carry, false); break;
        case 0x38: idle_cycle(); set_flag(status::Carry, true); break;
        case 0x58: idle_cycle(); set_flag(status::Interrupt, false); break;
        case 0x78: idle_cycle(); set_flag(status::Interrupt, true); break;
        case 0xD8: idle_cycle(); set_flag(status::Decimal, false); break;
        case 0xF8: idle_cycle(); set_flag(status::Decimal, true); break;
        case 0xB8: idle_cycle(); set_flag(status::Overflow, false); break;

        case 0xEA: idle_cycle(); break;  // NOP

        // Stack
        case 0x48:  // PHA
            idle_cycle();
            push(regs_.a);
            break;
        case 0x08:  // PHP: always pushes with B and unused set.
            idle_cycle();
            push(static_cast<std::uint8_t>(regs_.p | status::Break | status::Unused));
            break;
        case 0x68:  // PLA
            idle_cycle();
            read(static_cast<std::uint16_t>(StackBase | regs_.sp));
            regs_.a = pull();
            set_zn(regs_.a);
            break;
        case 0x28:  // PLP: B is not a real flag, and bit 5 always reads as 1.
            idle_cycle();
            read(static_cast<std::uint16_t>(StackBase | regs_.sp));
            regs_.p = static_cast<std::uint8_t>((pull() & ~status::Break) | status::Unused);
            break;

        // Jumps and subroutines
        case 0x4C:  // JMP absolute
            regs_.pc = fetch_word();
            break;
        case 0x6C: {  // JMP indirect, with the NMOS page-wrap bug
            const std::uint16_t pointer = fetch_word();
            const std::uint8_t lo = read(pointer);
            const std::uint8_t hi = read(static_cast<std::uint16_t>((pointer & 0xFF00) | ((pointer + 1) & 0x00FF)));
            regs_.pc = static_cast<std::uint16_t>(hi << 8 | lo);
            break;
        }
        case 0x20: {  // JSR
            const std::uint8_t lo = fetch();
            read(static_cast<std::uint16_t>(StackBase | regs_.sp));
            push(static_cast<std::uint8_t>(regs_.pc >> 8));
            push(static_cast<std::uint8_t>(regs_.pc & 0xFF));
            const std::uint8_t hi = read(regs_.pc);
            regs_.pc = static_cast<std::uint16_t>(hi << 8 | lo);
            break;
        }
        case 0x60: {  // RTS
            idle_cycle();
            read(static_cast<std::uint16_t>(StackBase | regs_.sp));
            const std::uint8_t lo = pull();
            const std::uint8_t hi = pull();
            regs_.pc = static_cast<std::uint16_t>(hi << 8 | lo);
            read(regs_.pc);
            ++regs_.pc;
            break;
        }
        case 0x40: {  // RTI
            idle_cycle();
            read(static_cast<std::uint16_t>(StackBase | regs_.sp));
            regs_.p = static_cast<std::uint8_t>((pull() & ~status::Break) | status::Unused);
            const std::uint8_t lo = pull();
            const std::uint8_t hi = pull();
            regs_.pc = static_cast<std::uint16_t>(hi << 8 | lo);
            break;
        }
        case 0x00:  // BRK is two bytes long: the padding byte is skipped.
            fetch();
            push_frame_and_vector(true, IrqVector);
            break;

        // Branches
        case 0x10: branch(!flag(status::Negative)); break;  // BPL
        case 0x30: branch(flag(status::Negative)); break;   // BMI
        case 0x50: branch(!flag(status::Overflow)); break;  // BVC
        case 0x70: branch(flag(status::Overflow)); break;   // BVS
        case 0x90: branch(!flag(status::Carry)); break;     // BCC
        case 0xB0: branch(flag(status::Carry)); break;      // BCS
        case 0xD0: branch(!flag(status::Zero)); break;      // BNE
        case 0xF0: branch(flag(status::Zero)); break;       // BEQ

        // ---- Unofficial opcodes, stable on NES hardware ----

        // NOPs. They read their operand, which keeps the bus timing right.
        case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA:
            idle_cycle();
            break;
        case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2:
            read_operand(M::Immediate);
            break;
        case 0x04: case 0x44: case 0x64:
            read_operand(M::ZeroPage);
            break;
        case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4:
            read_operand(M::ZeroPageX);
            break;
        case 0x0C:
            read_operand(M::Absolute);
            break;
        case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC:
            read_operand(M::AbsoluteX);
            break;

        // Combined read-modify-write instructions
        case 0x07: read_modify_write(M::ZeroPage, R::Slo); break;
        case 0x17: read_modify_write(M::ZeroPageX, R::Slo); break;
        case 0x0F: read_modify_write(M::Absolute, R::Slo); break;
        case 0x1F: read_modify_write(M::AbsoluteX, R::Slo); break;
        case 0x1B: read_modify_write(M::AbsoluteY, R::Slo); break;
        case 0x03: read_modify_write(M::IndirectX, R::Slo); break;
        case 0x13: read_modify_write(M::IndirectY, R::Slo); break;

        case 0x27: read_modify_write(M::ZeroPage, R::Rla); break;
        case 0x37: read_modify_write(M::ZeroPageX, R::Rla); break;
        case 0x2F: read_modify_write(M::Absolute, R::Rla); break;
        case 0x3F: read_modify_write(M::AbsoluteX, R::Rla); break;
        case 0x3B: read_modify_write(M::AbsoluteY, R::Rla); break;
        case 0x23: read_modify_write(M::IndirectX, R::Rla); break;
        case 0x33: read_modify_write(M::IndirectY, R::Rla); break;

        case 0x47: read_modify_write(M::ZeroPage, R::Sre); break;
        case 0x57: read_modify_write(M::ZeroPageX, R::Sre); break;
        case 0x4F: read_modify_write(M::Absolute, R::Sre); break;
        case 0x5F: read_modify_write(M::AbsoluteX, R::Sre); break;
        case 0x5B: read_modify_write(M::AbsoluteY, R::Sre); break;
        case 0x43: read_modify_write(M::IndirectX, R::Sre); break;
        case 0x53: read_modify_write(M::IndirectY, R::Sre); break;

        case 0x67: read_modify_write(M::ZeroPage, R::Rra); break;
        case 0x77: read_modify_write(M::ZeroPageX, R::Rra); break;
        case 0x6F: read_modify_write(M::Absolute, R::Rra); break;
        case 0x7F: read_modify_write(M::AbsoluteX, R::Rra); break;
        case 0x7B: read_modify_write(M::AbsoluteY, R::Rra); break;
        case 0x63: read_modify_write(M::IndirectX, R::Rra); break;
        case 0x73: read_modify_write(M::IndirectY, R::Rra); break;

        case 0xC7: read_modify_write(M::ZeroPage, R::Dcp); break;
        case 0xD7: read_modify_write(M::ZeroPageX, R::Dcp); break;
        case 0xCF: read_modify_write(M::Absolute, R::Dcp); break;
        case 0xDF: read_modify_write(M::AbsoluteX, R::Dcp); break;
        case 0xDB: read_modify_write(M::AbsoluteY, R::Dcp); break;
        case 0xC3: read_modify_write(M::IndirectX, R::Dcp); break;
        case 0xD3: read_modify_write(M::IndirectY, R::Dcp); break;

        case 0xE7: read_modify_write(M::ZeroPage, R::Isc); break;
        case 0xF7: read_modify_write(M::ZeroPageX, R::Isc); break;
        case 0xEF: read_modify_write(M::Absolute, R::Isc); break;
        case 0xFF: read_modify_write(M::AbsoluteX, R::Isc); break;
        case 0xFB: read_modify_write(M::AbsoluteY, R::Isc); break;
        case 0xE3: read_modify_write(M::IndirectX, R::Isc); break;
        case 0xF3: read_modify_write(M::IndirectY, R::Isc); break;

        // Combined load and store instructions
        case 0xA7: load(regs_.a, M::ZeroPage); regs_.x = regs_.a; break;
        case 0xB7: load(regs_.a, M::ZeroPageY); regs_.x = regs_.a; break;
        case 0xAF: load(regs_.a, M::Absolute); regs_.x = regs_.a; break;
        case 0xBF: load(regs_.a, M::AbsoluteY); regs_.x = regs_.a; break;
        case 0xA3: load(regs_.a, M::IndirectX); regs_.x = regs_.a; break;
        case 0xB3: load(regs_.a, M::IndirectY); regs_.x = regs_.a; break;

        case 0x87: store(static_cast<std::uint8_t>(regs_.a & regs_.x), M::ZeroPage); break;
        case 0x97: store(static_cast<std::uint8_t>(regs_.a & regs_.x), M::ZeroPageY); break;
        case 0x8F: store(static_cast<std::uint8_t>(regs_.a & regs_.x), M::Absolute); break;
        case 0x83: store(static_cast<std::uint8_t>(regs_.a & regs_.x), M::IndirectX); break;

        // Immediate combined instructions
        case 0xEB: alu(A::Sbc, M::Immediate); break;  // Same as $E9.

        case 0x0B: case 0x2B: {  // ANC: AND, then copy bit 7 into carry.
            regs_.a &= read_operand(M::Immediate);
            set_zn(regs_.a);
            set_flag(status::Carry, (regs_.a & 0x80) != 0);
            break;
        }
        case 0x4B: {  // ALR: AND, then LSR.
            regs_.a &= read_operand(M::Immediate);
            set_flag(status::Carry, (regs_.a & 0x01) != 0);
            regs_.a = static_cast<std::uint8_t>(regs_.a >> 1);
            set_zn(regs_.a);
            break;
        }
        case 0x6B: {  // ARR: AND, then ROR. Flags come from bits 6 and 5 (no decimal mode on NES).
            regs_.a &= read_operand(M::Immediate);
            regs_.a = static_cast<std::uint8_t>((regs_.a >> 1) | (flag(status::Carry) ? 0x80 : 0));
            set_zn(regs_.a);
            set_flag(status::Carry, (regs_.a & 0x40) != 0);
            set_flag(status::Overflow, (((regs_.a >> 6) ^ (regs_.a >> 5)) & 0x01) != 0);
            break;
        }
        case 0xCB: {  // AXS: X = (A & X) - immediate, without borrow. Flags as CMP.
            const std::uint8_t operand = read_operand(M::Immediate);
            const auto masked = static_cast<std::uint8_t>(regs_.a & regs_.x);
            set_flag(status::Carry, masked >= operand);
            regs_.x = static_cast<std::uint8_t>(masked - operand);
            set_zn(regs_.x);
            break;
        }
        case 0xBB: {  // LAS: A = X = SP = memory & SP.
            const auto value = static_cast<std::uint8_t>(read_operand(M::AbsoluteY) & regs_.sp);
            regs_.a = value;
            regs_.x = value;
            regs_.sp = value;
            set_zn(value);
            break;
        }

        // Unstable stores. SHY, SHX, AHX and TAS write (source & (high byte + 1)),
        // and on a page cross the target's high byte becomes that value.
        case 0x9C: store_high_masked(fetch_word(), regs_.x, regs_.y); break;  // SHY abs,X
        case 0x9E: store_high_masked(fetch_word(), regs_.y, regs_.x); break;  // SHX abs,Y
        case 0x9F:
            store_high_masked(fetch_word(), regs_.y, static_cast<std::uint8_t>(regs_.a & regs_.x));
            break;  // AHX abs,Y
        case 0x93: {  // AHX (zp),Y
            const std::uint8_t zp = fetch();
            const std::uint8_t lo = read(static_cast<std::uint16_t>(zp));
            const std::uint8_t hi = read(static_cast<std::uint16_t>(static_cast<std::uint8_t>(zp + 1)));
            store_high_masked(static_cast<std::uint16_t>(hi << 8 | lo), regs_.y,
                              static_cast<std::uint8_t>(regs_.a & regs_.x));
            break;
        }
        case 0x9B:  // TAS abs,Y: S = A & X, then stores S & (high byte + 1).
            regs_.sp = static_cast<std::uint8_t>(regs_.a & regs_.x);
            store_high_masked(fetch_word(), regs_.y, regs_.sp);
            break;

        // KIL: the CPU locks up until reset.
        case 0x02: case 0x12: case 0x22: case 0x32: case 0x42: case 0x52:
        case 0x62: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
            jammed_ = true;
            break;

        default:
            // Still unemulated: XAA ($8B) and LXA ($AB). Their results depend on a
            // chip-specific constant that differs between revisions.
            unsupported_hit_ = true;
            last_unsupported_ = opcode;
            idle_cycle();
            break;
    }
}

}  // namespace pixelpop::cpu
