#include "test_harness.hpp"

#include "pixelpop/save/save_limits.hpp"

using namespace pixelpop::save;

PP_TEST(nes_battery_ram_accepts_exactly_8_kib) {
    std::vector<std::uint8_t> save(limits::NesBatteryRam, 0x11);
    FitResult r = fit_save(save, limits::NesBatteryRam, limits::NesBatteryRam);
    PP_CHECK(r.ok);
    PP_CHECK_EQ(r.data.size(), limits::NesBatteryRam);
}

PP_TEST(nes_battery_ram_refuses_one_byte_over_the_limit) {
    std::vector<std::uint8_t> save(limits::NesBatteryRam + 1, 0x11);
    FitResult r = fit_save(save, limits::NesBatteryRam, limits::NesBatteryRam);
    PP_CHECK(!r.ok);
    PP_CHECK(!r.error.empty());
}

PP_TEST(short_save_is_padded_with_erased_flash_value) {
    std::vector<std::uint8_t> save = {0x01, 0x02, 0x03};
    FitResult r = fit_save(save, 16, 1024);
    PP_CHECK(r.ok);
    PP_CHECK_EQ(r.data.size(), 16u);
    PP_CHECK_EQ(r.data[0], 0x01);
    PP_CHECK_EQ(r.data[2], 0x03);
    PP_CHECK_EQ(r.data[3], 0xFF);
    PP_CHECK_EQ(r.data[15], 0xFF);
}

PP_TEST(gba_accepts_a_128_kib_flash_save_with_rtc_footer) {
    std::vector<std::uint8_t> save(limits::GbaMaxSave, 0x22);
    FitResult r = fit_save(save, limits::GbaFlash, limits::GbaMaxSave);
    PP_CHECK(r.ok);
    PP_CHECK_EQ(r.data.size(), limits::GbaMaxSave);
}

PP_TEST(gba_refuses_a_save_one_byte_over_the_flash_plus_footer) {
    std::vector<std::uint8_t> save(limits::GbaMaxSave + 1, 0x22);
    FitResult r = fit_save(save, limits::GbaFlash, limits::GbaMaxSave);
    PP_CHECK(!r.ok);
}

PP_TEST(a_129_kib_save_is_refused_by_the_gba_limit) {
    // 129 KiB matches no documented GBA chip, so it is above the limit.
    std::vector<std::uint8_t> save(129 * 1024, 0x33);
    FitResult r = fit_save(save, limits::GbaFlash, limits::GbaMaxSave);
    PP_CHECK(!r.ok);
}
