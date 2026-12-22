#pragma once

#include <cstdint>
#include <vector>

namespace pixelpop::nes {

// Ricoh 2A03 audio unit (NTSC): two pulse channels, triangle, noise, the DMC
// sample channel, and the frame counter. The console calls clock() once per CPU
// cycle and routes $4000-$4017 writes and the $4015 read here.
//
// The public surface below is fixed. Private members are up to the implementation.
class Apu {
public:
    Apu();

    void reset();

    // Output rate for take_samples(). Default 48000 Hz.
    void set_sample_rate(double hz);

    // Advance one CPU cycle. Call exactly once per CPU cycle.
    void clock();

    // address is in $4000-$4013, $4015 or $4017.
    void write(std::uint16_t address, std::uint8_t value);

    // $4015 read: length counter status and IRQ flags.
    std::uint8_t read_status();

    // Frame counter IRQ or DMC IRQ is pending (level-triggered).
    bool irq_asserted() const;

    // DMC sample fetch. When dmc_dma_pending() is true, the console reads
    // dmc_request_address() from the CPU bus and calls provide_dmc_byte() with the result.
    bool dmc_dma_pending() const;
    std::uint16_t dmc_request_address() const;
    void provide_dmc_byte(std::uint8_t value);

    // Appends mixed samples in [-1, 1] to out and empties the internal buffer.
    void take_samples(std::vector<float>& out);

private:
    // Envelope unit for the pulse and noise channels.
    struct Envelope {
        bool start = false;
        bool loop = false;        // same bit as the length counter halt flag
        bool constant = false;
        std::uint8_t volume = 0;  // 4-bit volume, or the envelope divider period
        std::uint8_t divider = 0;
        std::uint8_t decay = 0;

        std::uint8_t output() const { return constant ? volume : decay; }
    };

    struct Pulse {
        bool enabled = false;
        bool sweep_ones_complement = false;  // pulse 1 negates with one's complement
        bool sweep_enabled = false;
        bool sweep_negate = false;
        bool sweep_reload = false;
        std::uint8_t sweep_period = 0;
        std::uint8_t sweep_shift = 0;
        std::uint8_t sweep_divider = 0;
        std::uint8_t duty = 0;
        std::uint8_t phase = 0;    // duty sequencer step, 0-7
        std::uint16_t period = 0;  // 11-bit timer reload value
        std::uint16_t timer = 0;
        std::uint8_t length = 0;
        Envelope envelope;
    };

    struct Triangle {
        bool enabled = false;
        bool control = false;  // length counter halt and linear counter control flag
        bool linear_reload_flag = false;
        std::uint8_t linear_reload = 0;
        std::uint8_t linear_counter = 0;
        std::uint8_t phase = 0;  // 32-step sequencer
        std::uint16_t period = 0;
        std::uint16_t timer = 0;
        std::uint8_t length = 0;
    };

    struct Noise {
        bool enabled = false;
        bool mode = false;         // mode 1: short sequence, tap at bit 6
        std::uint16_t period = 0;  // CPU cycles between LFSR clocks
        std::uint16_t timer = 0;
        std::uint16_t lfsr = 1;
        std::uint8_t length = 0;
        Envelope envelope;
    };

    struct Dmc {
        bool irq_enable = false;
        bool loop = false;
        std::uint16_t period = 0;  // CPU cycles per output bit
        std::uint16_t timer = 0;
        std::uint8_t level = 0;    // 7-bit DAC level
        std::uint16_t sample_address = 0xC000;
        std::uint16_t sample_length = 1;
        std::uint16_t address = 0xC000;  // next byte to fetch
        std::uint16_t bytes_remaining = 0;
        bool buffer_full = false;
        std::uint8_t sample_buffer = 0;
        std::uint8_t shift = 0;
        std::uint8_t bits_remaining = 8;
        bool silent = true;
    };

    void write_pulse(Pulse& p, std::uint16_t reg, std::uint8_t value);
    void write_triangle(std::uint16_t reg, std::uint8_t value);
    void write_noise(std::uint16_t reg, std::uint8_t value);
    void write_dmc(std::uint16_t reg, std::uint8_t value);
    void write_channel_enable(std::uint8_t value);
    void write_frame_counter(std::uint8_t value);
    void restart_dmc();

    void clock_frame_counter();
    void clock_quarter_frame();
    void clock_half_frame();
    void clock_pulse_timer(Pulse& p);
    void clock_sweep(Pulse& p);
    void clock_triangle_timer();
    void clock_noise_timer();
    void clock_dmc_timer();
    void clock_dmc_output();
    static void clock_envelope(Envelope& e);
    static void clock_length(std::uint8_t& length, bool halt);
    static int sweep_target(const Pulse& p);
    static bool sweep_muted(const Pulse& p);

    double pulse_level(const Pulse& p) const;
    double triangle_level() const;
    double noise_level() const;
    double mix() const;

    Pulse pulse1_;
    Pulse pulse2_;
    Triangle triangle_;
    Noise noise_;
    Dmc dmc_;

    std::uint32_t frame_cycle_ = 0;  // position in the frame sequence, 1-based after a restart
    bool frame_five_step_ = false;
    bool frame_irq_inhibit_ = false;
    bool frame_irq_ = false;
    bool dmc_irq_ = false;
    bool odd_cycle_ = false;
    std::uint8_t frame_restart_in_ = 0;  // CPU cycles until a $4017 write restarts the sequence.

    double cycles_per_sample_ = 0.0;
    double sample_phase_ = 0.0;  // fractional CPU cycles since the last output sample
    double mix_sum_ = 0.0;
    std::uint32_t mix_count_ = 0;
    std::vector<float> samples_;
};

}  // namespace pixelpop::nes
