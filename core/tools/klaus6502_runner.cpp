// Runs Klaus Dormann's 6502 functional test against the PixelPop CPU core.
//
// The test is not bundled with this repository (its license is GPL-3.0 and
// the binary is large). Download the prebuilt image, then run:
//
//   pixelpop-klaus6502 6502_functional_test.bin
//
// The test is 64 KiB, loaded at $0000. Execution starts at $0400. On success
// the CPU reaches a `jmp *` trap at $3469. Any other trap address is a
// failure: look it up in 6502_functional_test.lst to find the failing check.

#include "pixelpop/cpu/mos6502.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>

namespace {

constexpr std::uint16_t StartAddress = 0x0400;
constexpr std::uint16_t SuccessTrap = 0x3469;
constexpr std::uint64_t MaxInstructions = 200'000'000;

class RamBus final : public pixelpop::cpu::Bus {
public:
    std::uint8_t read(std::uint16_t address) override { return memory[address]; }
    void write(std::uint16_t address, std::uint8_t value) override { memory[address] = value; }

    std::array<std::uint8_t, 0x10000> memory{};
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <6502_functional_test.bin>\n", argv[0]);
        return 2;
    }

    std::ifstream file(argv[1], std::ios::binary);
    if (!file) {
        std::fprintf(stderr, "error: cannot open %s\n", argv[1]);
        return 2;
    }

    RamBus bus;
    file.read(reinterpret_cast<char*>(bus.memory.data()), static_cast<std::streamsize>(bus.memory.size()));
    if (file.gcount() != static_cast<std::streamsize>(bus.memory.size())) {
        std::fprintf(stderr, "error: expected a 64 KiB image\n");
        return 2;
    }

    // The functional test is written for the original NMOS 6502, including
    // decimal mode, so it runs on the full variant rather than the NES CPU.
    pixelpop::cpu::Mos6502 cpu(bus, pixelpop::cpu::Mos6502Variant::Mos6502);
    cpu.registers().pc = StartAddress;

    for (std::uint64_t executed = 0; executed < MaxInstructions; ++executed) {
        const std::uint16_t before = cpu.registers().pc;
        cpu.step();
        if (cpu.registers().pc == before) {
            // A `jmp *` or `bxx *` trap: the CPU is looping on one address.
            if (before == SuccessTrap) {
                std::printf("PASS: 6502 functional test completed (%llu instructions)\n",
                            static_cast<unsigned long long>(executed + 1));
                return 0;
            }
            std::printf("FAIL: trapped at $%04X after %llu instructions\n", before,
                        static_cast<unsigned long long>(executed + 1));
            return 1;
        }
    }

    std::printf("FAIL: no trap after %llu instructions (last PC $%04X)\n",
                static_cast<unsigned long long>(MaxInstructions), cpu.registers().pc);
    return 1;
}
