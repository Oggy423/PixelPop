#include "test_harness.hpp"

#include <cstdio>

namespace pixelpop::testing {

std::vector<TestEntry>& registry() {
    static std::vector<TestEntry> tests;
    return tests;
}

int& failure_count() {
    static int failures = 0;
    return failures;
}

}  // namespace pixelpop::testing

int main() {
    using pixelpop::testing::failure_count;
    using pixelpop::testing::registry;

    int failed_tests = 0;
    for (const auto& test : registry()) {
        const int before = failure_count();
        test.fn();
        if (failure_count() != before) {
            ++failed_tests;
            std::printf("[FAIL] %s\n", test.name);
        } else {
            std::printf("[ ok ] %s\n", test.name);
        }
    }

    std::printf("\n%zu tests, %d failed\n", registry().size(), failed_tests);
    return failed_tests == 0 ? 0 : 1;
}
