#pragma once

// A deliberately small test harness, so the core has no test-framework
// dependency. Tests register themselves with PP_TEST and report failures
// through PP_CHECK and PP_CHECK_EQ.

#include <cstdio>
#include <vector>

namespace pixelpop::testing {

using TestFn = void (*)();

struct TestEntry {
    const char* name;
    TestFn fn;
};

std::vector<TestEntry>& registry();
int& failure_count();

struct Registrar {
    Registrar(const char* name, TestFn fn) { registry().push_back({name, fn}); }
};

}  // namespace pixelpop::testing

#define PP_TEST(name)                                                              \
    static void name();                                                            \
    static ::pixelpop::testing::Registrar name##_registrar{#name, &name};          \
    static void name()

#define PP_CHECK(condition)                                                        \
    do {                                                                           \
        if (!(condition)) {                                                        \
            std::fprintf(stderr, "  %s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, \
                         #condition);                                              \
            ++::pixelpop::testing::failure_count();                                \
        }                                                                          \
    } while (false)

#define PP_CHECK_EQ(actual, expected)                                              \
    do {                                                                           \
        const auto pp_actual_ = (actual);                                          \
        const auto pp_expected_ = (expected);                                      \
        if (!(pp_actual_ == pp_expected_)) {                                       \
            std::fprintf(stderr, "  %s:%d: %s == %s failed (got %llu, want %llu)\n", \
                         __FILE__, __LINE__, #actual, #expected,                   \
                         static_cast<unsigned long long>(pp_actual_),              \
                         static_cast<unsigned long long>(pp_expected_));           \
            ++::pixelpop::testing::failure_count();                                \
        }                                                                          \
    } while (false)
