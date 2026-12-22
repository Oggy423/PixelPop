#include "pixelpop/nes/apu.hpp"

#include <algorithm>
#include <cstddef>

namespace pixelpop::nes {

namespace {

constexpr double kCpuHz = 1789773.0;  // NTSC CPU clock
constexpr double kDefaultSampleRate = 48000.0;

// Samples buffered between take_samples() calls. clock() never allocates, so
// samples produced while the buffer is full are dropped.
constexpr std::size_t kSampleBufferCapacity = 16384;

constexpr std::uint8_t kLengthTable[32] = {
    10, 254, 20, 2,  40, 4,  80, 6,  160, 8,  60, 10, 14, 12, 26, 14,
    12, 16,  24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};

// Bit 7 is sequencer step 0.
constexpr std::uint8_t kDutyTable[4] = {0x40, 0x60, 0x78, 0x9F};

constexpr std::uint16_t kNoisePeriods[16] = {
    4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};

constexpr std::uint16_t kDmcRates[16] = {
    428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54};

}  // namespace

Apu::Apu() {
    samples_.reserve(kSampleBufferCapacity);
    set_sample_rate(kDefaultSampleRate);
    reset();
}

void Apu::reset() {
    pulse1_ = Pulse{};
    pulse1_.sweep_ones_complement = true;
    pulse2_ = Pulse{};

    triangle_ = Triangle{};

    noise_ = Noise{};
    noise_.period = kNoisePeriods[0];

    dmc_ = Dmc{};
    dmc_.period = kDmcRates[0];

    // Power-on value of $4017 is $00: 4-step mode with the frame IRQ enabled.
    frame_cycle_ = 0;
    frame_five_step_ = false;
    frame_irq_inhibit_ = false;
    frame_irq_ = false;
    dmc_irq_ = false;
    odd_cycle_ = false;
    frame_restart_in_ = 0;

    sample_phase_ = 0.0;
    mix_sum_ = 0.0;
    mix_count_ = 0;
    samples_.clear();
}

void Apu::set_sample_rate(double hz) {
    if (!(hz > 0.0)) {
        hz = kDefaultSampleRate;
    }
    // Never more than one output sample per CPU cycle.
    cycles_per_sample_ = std::max(1.0, kCpuHz / hz);
}

void Apu::clock() {
    if (frame_restart_in_ > 0 && --frame_restart_in_ == 0) {
        frame_cycle_ = 0;
    }
    clock_frame_counter();

    // Pulse timers run at half the CPU rate. Triangle, noise and DMC timers run every cycle.
    odd_cycle_ = !odd_cycle_;
    if (odd_cycle_) {
        clock_pulse_timer(pulse1_);
        clock_pulse_timer(pulse2_);
    }
    clock_triangle_timer();
    clock_noise_timer();
    clock_dmc_timer();

    mix_sum_ += mix();
    ++mix_count_;

    sample_phase_ += 1.0;
    if (sample_phase_ >= cycles_per_sample_) {
        sample_phase_ -= cycles_per_sample_;
        if (samples_.size() < samples_.capacity()) {
            samples_.push_back(static_cast<float>(mix_sum_ / mix_count_));
        }
        mix_sum_ = 0.0;
        mix_count_ = 0;
    }
}

void Apu::write(std::uint16_t address, std::uint8_t value) {
    const std::uint16_t reg = address & 0x03;
    if (address >= 0x4000 && address <= 0x4003) {
        write_pulse(pulse1_, reg, value);
    } else if (address >= 0x4004 && address <= 0x4007) {
        write_pulse(pulse2_, reg, value);
    } else if (address >= 0x4008 && address <= 0x400B) {
        write_triangle(reg, value);
    } else if (address >= 0x400C && address <= 0x400F) {
        write_noise(reg, value);
    } else if (address >= 0x4010 && address <= 0x4013) {
        write_dmc(reg, value);
    } else if (address == 0x4015) {
        write_channel_enable(value);
    } else if (address == 0x4017) {
        write_frame_counter(value);
    }
}

std::uint8_t Apu::read_status() {
    std::uint8_t status = 0;
    if (pulse1_.length > 0) {
        status |= 0x01;
    }
    if (pulse2_.length > 0) {
        status |= 0x02;
    }
    if (triangle_.length > 0) {
        status |= 0x04;
    }
    if (noise_.length > 0) {
        status |= 0x08;
    }
    if (dmc_.bytes_remaining > 0) {
        status |= 0x10;
    }
    if (frame_irq_) {
        status |= 0x40;
    }
    if (dmc_irq_) {
        status |= 0x80;
    }
    // Reading $4015 acknowledges the frame IRQ. The DMC flag is cleared only by writes.
    frame_irq_ = false;
    return status;
}

bool Apu::irq_asserted() const {
    return frame_irq_ || dmc_irq_;
}

bool Apu::dmc_dma_pending() const {
    return dmc_.bytes_remaining > 0 && !dmc_.buffer_full;
}

std::uint16_t Apu::dmc_request_address() const {
    return dmc_.address;
}

void Apu::provide_dmc_byte(std::uint8_t value) {
    if (!dmc_dma_pending()) {
        return;
    }
    dmc_.sample_buffer = value;
    dmc_.buffer_full = true;
    dmc_.address = (dmc_.address == 0xFFFF) ? 0x8000 : static_cast<std::uint16_t>(dmc_.address + 1);
    --dmc_.bytes_remaining;
    if (dmc_.bytes_remaining == 0) {
        if (dmc_.loop) {
            restart_dmc();
        } else if (dmc_.irq_enable) {
            dmc_irq_ = true;
        }
    }
}

void Apu::take_samples(std::vector<float>& out) {
    out.insert(out.end(), samples_.begin(), samples_.end());
    samples_.clear();
}

// Register writes.

void Apu::write_pulse(Pulse& p, std::uint16_t reg, std::uint8_t value) {
    switch (reg) {
        case 0:
            p.duty = value >> 6;
            p.envelope.loop = (value & 0x20) != 0;
            p.envelope.constant = (value & 0x10) != 0;
            p.envelope.volume = value & 0x0F;
            break;
        case 1:
            p.sweep_enabled = (value & 0x80) != 0;
            p.sweep_period = (value >> 4) & 0x07;
            p.sweep_negate = (value & 0x08) != 0;
            p.sweep_shift = value & 0x07;
            p.sweep_reload = true;
            break;
        case 2:
            p.period = static_cast<std::uint16_t>((p.period & 0x700) | value);
            break;
        case 3:
            // The period high bits take effect at the next timer reload; the timer count is not restarted.
            p.period = static_cast<std::uint16_t>((p.period & 0x0FF) | ((value & 0x07) << 8));
            if (p.enabled) {
                p.length = kLengthTable[value >> 3];
            }
            p.phase = 0;
            p.envelope.start = true;
            break;
        default:
            break;
    }
}

void Apu::write_triangle(std::uint16_t reg, std::uint8_t value) {
    switch (reg) {
        case 0:
            triangle_.control = (value & 0x80) != 0;
            triangle_.linear_reload = value & 0x7F;
            break;
        case 2:
            triangle_.period = static_cast<std::uint16_t>((triangle_.period & 0x700) | value);
            break;
        case 3:
            triangle_.period = static_cast<std::uint16_t>((triangle_.period & 0x0FF) | ((value & 0x07) << 8));
            if (triangle_.enabled) {
                triangle_.length = kLengthTable[value >> 3];
            }
            triangle_.linear_reload_flag = true;
            break;
        default:
            break;
    }
}

void Apu::write_noise(std::uint16_t reg, std::uint8_t value) {
    switch (reg) {
        case 0:
            noise_.envelope.loop = (value & 0x20) != 0;
            noise_.envelope.constant = (value & 0x10) != 0;
            noise_.envelope.volume = value & 0x0F;
            break;
        case 2:
            noise_.mode = (value & 0x80) != 0;
            noise_.period = kNoisePeriods[value & 0x0F];
            break;
        case 3:
            if (noise_.enabled) {
                noise_.length = kLengthTable[value >> 3];
            }
            noise_.envelope.start = true;
            break;
        default:
            break;
    }
}

void Apu::write_dmc(std::uint16_t reg, std::uint8_t value) {
    switch (reg) {
        case 0:
            dmc_.irq_enable = (value & 0x80) != 0;
            dmc_.loop = (value & 0x40) != 0;
            dmc_.period = kDmcRates[value & 0x0F];
            if (!dmc_.irq_enable) {
                dmc_irq_ = false;
            }
            break;
        case 1:
            dmc_.level = value & 0x7F;
            break;
        case 2:
            dmc_.sample_address = static_cast<std::uint16_t>(0xC000 | (value << 6));
            break;
        case 3:
            dmc_.sample_length = static_cast<std::uint16_t>((value << 4) | 1);
            break;
        default:
            break;
    }
}

void Apu::write_channel_enable(std::uint8_t value) {
    pulse1_.enabled = (value & 0x01) != 0;
    if (!pulse1_.enabled) {
        pulse1_.length = 0;
    }
    pulse2_.enabled = (value & 0x02) != 0;
    if (!pulse2_.enabled) {
        pulse2_.length = 0;
    }
    triangle_.enabled = (value & 0x04) != 0;
    if (!triangle_.enabled) {
        triangle_.length = 0;
    }
    noise_.enabled = (value & 0x08) != 0;
    if (!noise_.enabled) {
        noise_.length = 0;
    }
    if ((value & 0x10) != 0) {
        if (dmc_.bytes_remaining == 0) {
            restart_dmc();
        }
    } else {
        dmc_.bytes_remaining = 0;
    }
    dmc_irq_ = false;
}

void Apu::write_frame_counter(std::uint8_t value) {
    frame_five_step_ = (value & 0x80) != 0;
    frame_irq_inhibit_ = (value & 0x40) != 0;
    if (frame_irq_inhibit_) {
        frame_irq_ = false;
    }
    // The sequence restarts 3 or 4 CPU cycles after the write, depending on
    // whether the write fell on an odd or even cycle.
    frame_restart_in_ = odd_cycle_ ? 4 : 3;
    if (frame_five_step_) {
        clock_quarter_frame();
        clock_half_frame();
    }
}

void Apu::restart_dmc() {
    dmc_.address = dmc_.sample_address;
    dmc_.bytes_remaining = dmc_.sample_length;
}

// Frame counter. frame_cycle_ counts clocks since the sequence restarted; the
// event for cycle N fires on the Nth clock. The 4-step sequence is 29830 cycles
// long and the 5-step sequence is 37282 cycles long.

void Apu::clock_frame_counter() {
    ++frame_cycle_;
    const bool five_step = frame_five_step_;

    if (!five_step && frame_cycle_ >= 29828 && frame_cycle_ <= 29830 && !frame_irq_inhibit_) {
        frame_irq_ = true;
    }

    switch (frame_cycle_) {
        case 7457:
        case 22371:
            clock_quarter_frame();
            break;
        case 14913:
            clock_quarter_frame();
            clock_half_frame();
            break;
        case 29829:
            if (!five_step) {
                clock_quarter_frame();
                clock_half_frame();
            }
            break;
        case 37281:
            if (five_step) {
                clock_quarter_frame();
                clock_half_frame();
            }
            break;
        default:
            break;
    }

    if (frame_cycle_ == (five_step ? 37282u : 29830u)) {
        frame_cycle_ = 0;
    }
}

void Apu::clock_quarter_frame() {
    clock_envelope(pulse1_.envelope);
    clock_envelope(pulse2_.envelope);
    clock_envelope(noise_.envelope);

    if (triangle_.linear_reload_flag) {
        triangle_.linear_counter = triangle_.linear_reload;
    } else if (triangle_.linear_counter > 0) {
        --triangle_.linear_counter;
    }
    if (!triangle_.control) {
        triangle_.linear_reload_flag = false;
    }
}

void Apu::clock_half_frame() {
    clock_length(pulse1_.length, pulse1_.envelope.loop);
    clock_length(pulse2_.length, pulse2_.envelope.loop);
    clock_length(triangle_.length, triangle_.control);
    clock_length(noise_.length, noise_.envelope.loop);
    clock_sweep(pulse1_);
    clock_sweep(pulse2_);
}

// Channel clocks.

void Apu::clock_pulse_timer(Pulse& p) {
    if (p.timer == 0) {
        p.timer = p.period;
        p.phase = static_cast<std::uint8_t>((p.phase + 1) & 0x07);
    } else {
        --p.timer;
    }
}

void Apu::clock_sweep(Pulse& p) {
    if (p.sweep_reload) {
        p.sweep_divider = p.sweep_period;
        p.sweep_reload = false;
    } else if (p.sweep_divider == 0) {
        p.sweep_divider = p.sweep_period;
        if (p.sweep_enabled && p.sweep_shift != 0 && !sweep_muted(p)) {
            p.period = static_cast<std::uint16_t>(sweep_target(p));
        }
    } else {
        --p.sweep_divider;
    }
}

void Apu::clock_triangle_timer() {
    if (triangle_.timer == 0) {
        triangle_.timer = triangle_.period;
        // The sequencer only advances while both counters are non-zero.
        if (triangle_.length > 0 && triangle_.linear_counter > 0) {
            triangle_.phase = static_cast<std::uint8_t>((triangle_.phase + 1) & 0x1F);
        }
    } else {
        --triangle_.timer;
    }
}

void Apu::clock_noise_timer() {
    // The period table gives CPU cycles between LFSR clocks.
    if (noise_.timer > 0) {
        --noise_.timer;
    }
    if (noise_.timer == 0) {
        noise_.timer = noise_.period;
        const int tap = noise_.mode ? 6 : 1;
        const std::uint16_t feedback = static_cast<std::uint16_t>((noise_.lfsr ^ (noise_.lfsr >> tap)) & 1);
        noise_.lfsr = static_cast<std::uint16_t>((noise_.lfsr >> 1) | (feedback << 14));
    }
}

void Apu::clock_dmc_timer() {
    if (dmc_.timer > 0) {
        --dmc_.timer;
    }
    if (dmc_.timer == 0) {
        dmc_.timer = dmc_.period;
        clock_dmc_output();
    }
}

void Apu::clock_dmc_output() {
    if (!dmc_.silent) {
        if ((dmc_.shift & 1) != 0) {
            if (dmc_.level <= 125) {
                dmc_.level = static_cast<std::uint8_t>(dmc_.level + 2);
            }
        } else if (dmc_.level >= 2) {
            dmc_.level = static_cast<std::uint8_t>(dmc_.level - 2);
        }
    }
    dmc_.shift = static_cast<std::uint8_t>(dmc_.shift >> 1);
    if (--dmc_.bits_remaining == 0) {
        dmc_.bits_remaining = 8;
        if (dmc_.buffer_full) {
            dmc_.silent = false;
            dmc_.shift = dmc_.sample_buffer;
            dmc_.buffer_full = false;
        } else {
            dmc_.silent = true;
        }
    }
}

void Apu::clock_envelope(Envelope& e) {
    if (e.start) {
        e.start = false;
        e.decay = 15;
        e.divider = e.volume;
    } else if (e.divider == 0) {
        e.divider = e.volume;
        if (e.decay > 0) {
            --e.decay;
        } else if (e.loop) {
            e.decay = 15;
        }
    } else {
        --e.divider;
    }
}

void Apu::clock_length(std::uint8_t& length, bool halt) {
    if (!halt && length > 0) {
        --length;
    }
}

int Apu::sweep_target(const Pulse& p) {
    const int change = p.period >> p.sweep_shift;
    if (!p.sweep_negate) {
        return p.period + change;
    }
    return p.period - change - (p.sweep_ones_complement ? 1 : 0);
}

bool Apu::sweep_muted(const Pulse& p) {
    return p.period < 8 || sweep_target(p) > 0x7FF;
}

// Mixer. Output is unipolar: silence is 0 and the loudest combination is about 1.

double Apu::pulse_level(const Pulse& p) const {
    if (p.length == 0 || sweep_muted(p)) {
        return 0.0;
    }
    if (((kDutyTable[p.duty] >> (7 - p.phase)) & 1) == 0) {
        return 0.0;
    }
    return static_cast<double>(p.envelope.output());
}

double Apu::triangle_level() const {
    // Silenced by either counter. Hardware holds the last phase as DC here; this
    // model outputs 0 instead. See the report note on the triangle.
    if (triangle_.length == 0 || triangle_.linear_counter == 0) {
        return 0.0;
    }
    // Periods below 2 are ultrasonic: the DAC sits halfway between 7 and 8.
    if (triangle_.period < 2) {
        return 7.5;
    }
    const int phase = triangle_.phase;
    return phase < 16 ? 15.0 - phase : phase - 16.0;
}

double Apu::noise_level() const {
    if (noise_.length == 0 || (noise_.lfsr & 1) != 0) {
        return 0.0;
    }
    return static_cast<double>(noise_.envelope.output());
}

double Apu::mix() const {
    const double pulse_sum = pulse_level(pulse1_) + pulse_level(pulse2_);
    double pulse_out = 0.0;
    if (pulse_sum > 0.0) {
        pulse_out = 95.88 / (8128.0 / pulse_sum + 100.0);
    }

    const double tnd_sum = triangle_level() / 8227.0 + noise_level() / 12241.0 + dmc_.level / 22638.0;
    double tnd_out = 0.0;
    if (tnd_sum > 0.0) {
        tnd_out = 159.79 / (1.0 / tnd_sum + 100.0);
    }
    return pulse_out + tnd_out;
}

}  // namespace pixelpop::nes
