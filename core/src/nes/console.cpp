#include "pixelpop/nes/console.hpp"

#include <utility>

namespace pixelpop::nes {

// The CPU's view of the machine. Each access advances the machine by one CPU
// cycle before the access itself happens, so reads see the state the hardware
// would present at that cycle.
class Console::CpuBus final : public pixelpop::cpu::Bus {
public:
    explicit CpuBus(Console& console) : console_(console) {}

    std::uint8_t read(std::uint16_t address) override {
        console_.tick();
        return console_.read_bus(address);
    }

    void write(std::uint16_t address, std::uint8_t value) override {
        console_.tick();
        console_.write_bus(address, value);
    }

private:
    Console& console_;
};

Console::Console(std::unique_ptr<Mapper> mapper) : mapper_(std::move(mapper)) {
    ppu_.connect(*mapper_);
    bus_ = std::make_unique<CpuBus>(*this);
    cpu_ = std::make_unique<pixelpop::cpu::Mos6502>(*bus_);
}

Console::~Console() = default;

std::unique_ptr<Console> Console::create(CartridgeImage image, std::string& error) {
    std::unique_ptr<Mapper> mapper = create_mapper(std::move(image), error);
    if (!mapper) {
        return nullptr;
    }
    std::unique_ptr<Console> console(new Console(std::move(mapper)));
    console->reset();
    return console;
}

void Console::reset() {
    // Devices first, so the CPU's 7-cycle reset sequence runs against them.
    mapper_->reset();
    ppu_.reset();
    apu_.reset();
    pad_shift_ = {};
    strobe_ = false;
    open_bus_ = 0;
    nmi_previous_ = false;
    dma_busy_ = false;
    cpu_->reset();
}

bool Console::run_frame() {
    for (;;) {
        cpu_->step();
        // A jammed CPU returns from step() without using any cycles, so the
        // PPU would never advance. Report it instead of spinning forever.
        if (cpu_->jammed()) {
            return false;
        }
        if (ppu_.take_frame_ready()) {
            ++frames_;
            return true;
        }
    }
}

void Console::set_buttons(int pad_index, std::uint8_t buttons) {
    if (pad_index < 0 || pad_index > 1) {
        return;
    }
    pad_state_[static_cast<std::size_t>(pad_index)] = buttons;
}

void Console::tick() {
    ++machine_cycles_;

    // The PPU runs three dots per CPU cycle. NMI is checked after each dot, so
    // the edge is seen on the dot the vblank flag is set rather than up to two
    // dots later.
    for (int dot = 0; dot < 3; ++dot) {
        ppu_.tick();
        update_nmi();
    }
    apu_.clock();
    update_irq();

    // The DMC can take the bus between CPU cycles. The guard stops a DMA that
    // is already running from starting another one.
    if (!dma_busy_ && apu_.dmc_dma_pending()) {
        service_dmc_dma();
    }
}

void Console::update_nmi() {
    const bool nmi = ppu_.nmi_output();
    if (nmi && !nmi_previous_) {
        cpu_->request_nmi();
    }
    nmi_previous_ = nmi;
}

void Console::update_irq() {
    cpu_->set_irq_line(apu_.irq_asserted() || mapper_->irq_asserted());
}

void Console::service_dmc_dma() {
    dma_busy_ = true;
    const std::uint16_t address = apu_.dmc_request_address();

    // The DMC halts the CPU for about four cycles. The first was already
    // counted by the tick that noticed the request. These three are the
    // remaining halt, dummy and alignment cycles, and the sample byte is read
    // as the fourth.
    tick();
    tick();
    tick();
    const std::uint8_t value = read_bus(address);
    apu_.provide_dmc_byte(value);

    dma_busy_ = false;
}

void Console::oam_dma(std::uint8_t page) {
    dma_busy_ = true;

    // The write to $4014 has already used its cycle. The CPU then halts for
    // one cycle, plus one alignment cycle when the DMA starts on an odd cycle,
    // and copies 256 bytes at two cycles each: 513 cycles, or 514 when odd.
    const bool align = (machine_cycles_ & 1) != 0;
    tick();
    if (align) {
        tick();
    }

    const std::uint16_t base = static_cast<std::uint16_t>(page << 8);
    for (int i = 0; i < 256; ++i) {
        tick();
        const std::uint8_t value = read_bus(static_cast<std::uint16_t>(base + i));
        tick();
        ppu_.oam_dma_write(value);
    }

    dma_busy_ = false;
}

std::uint8_t Console::read_pad(int index) {
    std::uint8_t bit = 0;
    if (strobe_) {
        // While strobe is high the pad is continuously reloaded, so reads
        // keep returning the A button.
        bit = pad_state_[static_cast<std::size_t>(index)] & 1;
    } else {
        std::uint8_t& shift = pad_shift_[static_cast<std::size_t>(index)];
        bit = shift & 1;
        // After eight reads the shift register fills with ones, as on the
        // hardware.
        shift = static_cast<std::uint8_t>((shift >> 1) | 0x80);
    }
    return static_cast<std::uint8_t>(0x40 | bit);
}

std::uint8_t Console::read_bus(std::uint16_t address) {
    std::uint8_t value = open_bus_;

    if (address < 0x2000) {
        value = ram_[address & 0x07FF];
    } else if (address < 0x4000) {
        value = ppu_.read(address & 0x0007);
    } else if (address == 0x4015) {
        // Bit 5 is open bus on this register.
        value = static_cast<std::uint8_t>((apu_.read_status() & 0xDF) | (open_bus_ & 0x20));
    } else if (address == 0x4016) {
        value = read_pad(0);
    } else if (address == 0x4017) {
        value = read_pad(1);
    } else if (address >= 0x6000) {
        value = mapper_->cpu_read(address);
    }
    // $4000-$4014, $4018-$5FFF are write-only or unused: the bus keeps its value.

    open_bus_ = value;
    return value;
}

void Console::write_bus(std::uint16_t address, std::uint8_t value) {
    open_bus_ = value;

    if (address < 0x2000) {
        ram_[address & 0x07FF] = value;
    } else if (address < 0x4000) {
        ppu_.write(address & 0x0007, value);
    } else if (address == 0x4014) {
        oam_dma(value);
    } else if (address == 0x4016) {
        strobe_ = (value & 1) != 0;
        if (strobe_) {
            pad_shift_ = pad_state_;
        }
    } else if (address < 0x4018) {
        // $4000-$4013, $4015 and $4017 go to the APU.
        apu_.write(address, value);
    } else if (address >= 0x6000) {
        mapper_->set_cpu_cycle(machine_cycles_);
        mapper_->cpu_write(address, value);
    }
}

std::uint8_t Console::peek(std::uint16_t address) const {
    if (address < 0x2000) {
        return ram_[address & 0x07FF];
    }
    if (address >= 0x6000) {
        return mapper_->cpu_read(address);
    }
    return open_bus_;
}

}  // namespace pixelpop::nes
