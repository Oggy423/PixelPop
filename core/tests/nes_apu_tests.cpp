#include "test_harness.hpp"

#include "pixelpop/nes/apu.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using pixelpop::nes::Apu;

void clock_n(Apu& apu, std::uint32_t cycles) {
    for (std::uint32_t i = 0; i < cycles; ++i) {
        apu.clock();
    }
}

std::vector<float> drain(Apu& apu) {
    std::vector<float> out;
    apu.take_samples(out);
    return out;
}

bool any_nonzero(const std::vector<float>& samples) {
    return std::any_of(samples.begin(), samples.end(), [](float v) { return v != 0.0f; });
}

bool all_in_unit_range(const std::vector<float>& samples) {
    return std::all_of(samples.begin(), samples.end(), [](float v) { return v >= 0.0f && v <= 1.0f; });
}

}  // namespace

PP_TEST(apu_length_table_lookup_through_4003) {
    // Index 0 gives 10 counts. The half-frame clocks fall at cycles 14913 and 29829 of each frame.
    // The 10th half-frame clock is at cycle 149149.
    Apu apu;
    apu.write(0x4015, 0x01);
    apu.write(0x4000, 0x00);  // halt clear
    apu.write(0x4003, 0x00);
    clock_n(apu, 149148);
    PP_CHECK(apu.read_status() & 0x01);
    apu.clock();
    PP_CHECK(!(apu.read_status() & 0x01));

    // Index 31 gives 30 counts. The 30th half-frame clock is at cycle 447449.
    Apu last;
    last.write(0x4015, 0x01);
    last.write(0x4000, 0x00);
    last.write(0x4003, 0xF8);
    clock_n(last, 447448);
    PP_CHECK(last.read_status() & 0x01);
    last.clock();
    PP_CHECK(!(last.read_status() & 0x01));
}

PP_TEST(apu_frame_irq_asserts_in_four_step_and_status_read_clears_it) {
    Apu apu;
    clock_n(apu, 29827);
    PP_CHECK(!apu.irq_asserted());
    apu.clock();  // cycle 29828
    PP_CHECK(apu.irq_asserted());
    PP_CHECK(apu.read_status() & 0x40);
    PP_CHECK(!apu.irq_asserted());
    PP_CHECK(!(apu.read_status() & 0x40));
}

PP_TEST(apu_frame_irq_inhibit_via_4017_bit6) {
    Apu apu;
    apu.write(0x4017, 0x40);
    clock_n(apu, 2 * 29830);
    PP_CHECK(!apu.irq_asserted());
    PP_CHECK(!(apu.read_status() & 0x40));

    // Writing with inhibit set also clears a pending frame IRQ.
    Apu pending;
    clock_n(pending, 29828);
    PP_CHECK(pending.irq_asserted());
    pending.write(0x4017, 0x40);
    PP_CHECK(!pending.irq_asserted());
}

PP_TEST(apu_five_step_mode_raises_no_frame_irq) {
    Apu apu;
    apu.write(0x4017, 0x80);
    clock_n(apu, 2 * 37282);
    PP_CHECK(!apu.irq_asserted());
}

PP_TEST(apu_status_reports_length_counters_and_disable_clears_them) {
    Apu apu;
    PP_CHECK_EQ(apu.read_status(), 0);  // all channels silent at power-on
    apu.write(0x4015, 0x0F);
    apu.write(0x4003, 0x08);
    apu.write(0x4007, 0x08);
    apu.write(0x400B, 0x08);
    apu.write(0x400F, 0x08);
    PP_CHECK_EQ(apu.read_status() & 0x0F, 0x0F);

    apu.write(0x4015, 0x00);
    PP_CHECK_EQ(apu.read_status(), 0);
    apu.write(0x4003, 0x08);  // channel disabled, so the length counter must not load
    PP_CHECK_EQ(apu.read_status(), 0);
}

PP_TEST(apu_enabled_pulse_produces_nonzero_samples) {
    Apu apu;
    apu.write(0x4015, 0x01);
    apu.write(0x4000, 0xBF);  // duty 2, constant volume 15
    apu.write(0x4002, 0x80);
    apu.write(0x4003, 0x08);  // timer 128, length 254
    clock_n(apu, 5000);
    const std::vector<float> samples = drain(apu);
    PP_CHECK(!samples.empty());
    PP_CHECK(any_nonzero(samples));
    PP_CHECK(all_in_unit_range(samples));

    // One pulse at full volume gives 95.88 / (8128 / 15 + 100), about 0.14937.
    float peak = 0.0f;
    for (float v : samples) {
        peak = std::max(peak, v);
    }
    PP_CHECK(std::fabs(peak - 0.14937f) < 1e-3f);
}

PP_TEST(apu_enabled_noise_produces_samples) {
    Apu apu;
    apu.write(0x4015, 0x08);
    apu.write(0x400C, 0x1F);  // constant volume 15
    apu.write(0x400E, 0x00);  // period 4
    apu.write(0x400F, 0x08);
    clock_n(apu, 5000);
    const std::vector<float> samples = drain(apu);
    PP_CHECK(any_nonzero(samples));
    PP_CHECK(all_in_unit_range(samples));
}

PP_TEST(apu_dmc_request_address_for_4012_zero_is_c000) {
    Apu apu;
    apu.write(0x4012, 0x00);  // address $C000
    apu.write(0x4013, 0x00);  // length 1 byte
    apu.write(0x4015, 0x10);
    PP_CHECK(apu.dmc_dma_pending());
    PP_CHECK_EQ(apu.dmc_request_address(), 0xC000);
    PP_CHECK(apu.read_status() & 0x10);

    apu.provide_dmc_byte(0xAA);
    PP_CHECK(!apu.dmc_dma_pending());
    PP_CHECK(!(apu.read_status() & 0x10));
}

PP_TEST(apu_dmc_irq_when_sample_ends_without_loop) {
    Apu apu;
    apu.write(0x4010, 0x80);  // IRQ enabled, no loop
    apu.write(0x4013, 0x00);  // length 1 byte
    apu.write(0x4015, 0x10);
    apu.provide_dmc_byte(0x55);
    PP_CHECK(apu.irq_asserted());
    PP_CHECK(apu.read_status() & 0x80);
    PP_CHECK(apu.irq_asserted());  // a status read does not clear the DMC flag
    apu.write(0x4015, 0x00);
    PP_CHECK(!apu.irq_asserted());
}

PP_TEST(apu_triangle_linear_counter_zero_silences_output) {
    Apu apu;
    apu.write(0x4015, 0x04);
    apu.write(0x4008, 0x00);  // linear reload 0
    apu.write(0x400A, 0x10);
    apu.write(0x400B, 0x08);
    clock_n(apu, 20000);
    const std::vector<float> silent = drain(apu);
    PP_CHECK(!silent.empty());
    PP_CHECK(!any_nonzero(silent));

    // With a non-zero reload, the first quarter-frame loads the linear counter and the triangle sounds.
    Apu active;
    active.write(0x4015, 0x04);
    active.write(0x4008, 0x7F);  // linear reload 127, control clear
    active.write(0x400A, 0x10);
    active.write(0x400B, 0x08);
    clock_n(active, 7458);
    drain(active);
    clock_n(active, 5000);
    PP_CHECK(any_nonzero(drain(active)));
}

PP_TEST(apu_ultrasonic_triangle_outputs_midpoint) {
    // Period 0 is ultrasonic. The DAC sits at 7.5, which gives 159.79 / (1 / (7.5 / 8227) + 100), about 0.13351.
    Apu apu;
    apu.write(0x4015, 0x04);
    apu.write(0x4008, 0x80 | 0x7F);  // control set: halts length, keeps the linear counter reloading
    apu.write(0x400A, 0x00);
    apu.write(0x400B, 0x08);
    clock_n(apu, 7458);
    drain(apu);
    clock_n(apu, 2000);
    const std::vector<float> samples = drain(apu);
    PP_CHECK(!samples.empty());
    PP_CHECK(std::all_of(samples.begin(), samples.end(),
                         [](float v) { return std::fabs(v - 0.13351f) < 1e-3f; }));
}

PP_TEST(apu_emits_about_one_sample_per_48k_output_period) {
    // 1789773 CPU cycles is one second, which should produce 48000 samples at the default rate.
    Apu apu;
    std::vector<float> samples;
    std::uint32_t remaining = 1789773;
    while (remaining > 0) {
        const std::uint32_t chunk = std::min<std::uint32_t>(remaining, 100000);
        clock_n(apu, chunk);
        apu.take_samples(samples);
        remaining -= chunk;
    }
    const std::size_t count = samples.size();
    PP_CHECK(count >= 47999u && count <= 48001u);
}
