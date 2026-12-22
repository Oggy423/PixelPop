// Headless NES runner for development and test ROMs.
//
//   pixelpop-nes-runner <game.nes> [--frames N] [--ppm FILE]
//   pixelpop-nes-runner <nestest.nes> --trace [N]
//
// Frame mode runs N frames (default 3600). If the ROM reports through Blargg's
// PRG RAM protocol, the run stops as soon as it finishes and prints the result.
// Trace mode starts at $C000 like nestest.log and prints one line per
// instruction, without the disassembly and PPU columns.

#include "pixelpop/nes/cartridge.hpp"
#include "pixelpop/nes/console.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

using pixelpop::nes::Console;

struct Options {
    std::string rom_path;
    std::string ppm_path;
    int frames = 3600;
    bool trace = false;
    long long trace_limit = 8991;  // Length of nestest.log.
};

bool read_file(const std::string& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    out.assign(data.begin(), data.end());
    return true;
}

bool parse_args(int argc, char** argv, Options& opt) {
    if (argc < 2) {
        return false;
    }
    opt.rom_path = argv[1];
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            opt.frames = std::atoi(argv[++i]);
        } else if (arg == "--ppm" && i + 1 < argc) {
            opt.ppm_path = argv[++i];
        } else if (arg == "--trace") {
            opt.trace = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                opt.trace_limit = std::atoll(argv[++i]);
            }
        } else {
            return false;
        }
    }
    return true;
}

// Blargg's test ROMs report through PRG RAM. $6000 is $80 while the test runs,
// $81 when it wants a reset, and otherwise the result (0 means passed). The
// signature at $6001-$6003 identifies the protocol and $6004 holds the text.
struct BlarggState {
    bool has_signature = false;
    std::uint8_t status = 0;
    std::string text;
};

BlarggState read_blargg(const Console& console) {
    BlarggState state;
    state.has_signature = console.peek(0x6001) == 0xDE && console.peek(0x6002) == 0xB0 &&
                          console.peek(0x6003) == 0x61;
    state.status = console.peek(0x6000);
    for (std::uint32_t address = 0x6004; address < 0x8000; ++address) {
        const std::uint8_t c = console.peek(static_cast<std::uint16_t>(address));
        if (c == 0) {
            break;
        }
        state.text.push_back(static_cast<char>(c));
    }
    return state;
}

bool write_ppm(const std::string& path, const std::uint32_t* pixels) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out << "P6\n256 240\n255\n";
    for (int i = 0; i < 256 * 240; ++i) {
        const std::uint32_t c = pixels[i];
        const char rgb[3] = {
            static_cast<char>((c >> 16) & 0xFF),
            static_cast<char>((c >> 8) & 0xFF),
            static_cast<char>(c & 0xFF),
        };
        out.write(rgb, 3);
    }
    return static_cast<bool>(out);
}

int run_frames(Console& console, const Options& opt) {
    for (int frame = 0; frame < opt.frames; ++frame) {
        if (!console.run_frame()) {
            const std::uint16_t pc = console.cpu().registers().pc;
            std::printf("CPU jammed at frame %d, PC $%04X, opcode $%02X (KIL)\n", frame, pc,
                        console.peek(pc));
            return 2;
        }

        const BlarggState blargg = read_blargg(console);
        if (blargg.has_signature) {
            if (blargg.status == 0x81) {
                console.reset();  // The test asked for a reset button press.
                continue;
            }
            if (blargg.status != 0x80) {
                std::printf("%s\n", blargg.text.c_str());
                std::printf("result: %s (status $%02X, frame %d)\n",
                            blargg.status == 0 ? "PASS" : "FAIL", blargg.status, frame);
                if (!opt.ppm_path.empty()) {
                    write_ppm(opt.ppm_path, console.framebuffer());
                }
                return blargg.status == 0 ? 0 : 1;
            }
        }
    }

    const BlarggState final_state = read_blargg(console);
    std::printf("ran %d frames (test protocol %s, status $%02X)\n", opt.frames,
                final_state.has_signature ? "found" : "not found", final_state.status);
    if (!final_state.text.empty()) {
        std::printf("%s\n", final_state.text.c_str());
    }
    if (!opt.ppm_path.empty() && !write_ppm(opt.ppm_path, console.framebuffer())) {
        std::printf("could not write %s\n", opt.ppm_path.c_str());
        return 1;
    }
    return 0;
}

int run_trace(Console& console, const Options& opt) {
    // nestest.log starts at $C000 with the registers and cycle count left by
    // the reset sequence (P:24 SP:FD CYC:7).
    auto& cpu = console.cpu();
    cpu.registers().pc = 0xC000;

    for (long long line = 0; line < opt.trace_limit; ++line) {
        const pixelpop::cpu::Registers& r = cpu.registers();
        std::printf("%04X A:%02X X:%02X Y:%02X P:%02X SP:%02X CYC:%llu\n", r.pc, r.a, r.x, r.y,
                    r.p, r.sp, static_cast<unsigned long long>(cpu.cycles()));
        if (cpu.jammed()) {
            std::printf("CPU jammed\n");
            return 2;
        }
        cpu.step();
    }

    // nestest keeps its result codes at $02 and $03. Both zero means every
    // test passed.
    std::printf("result: $02=%02X $03=%02X\n", console.peek(0x0002), console.peek(0x0003));
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!parse_args(argc, argv, opt)) {
        std::fprintf(stderr, "usage: %s <rom.nes> [--frames N] [--ppm FILE] [--trace [N]]\n", argv[0]);
        return 1;
    }

    std::vector<std::uint8_t> file;
    if (!read_file(opt.rom_path, file)) {
        std::fprintf(stderr, "cannot read %s\n", opt.rom_path.c_str());
        return 1;
    }

    pixelpop::nes::CartridgeImage image;
    std::string error;
    if (!pixelpop::nes::parse_ines(file, image, error)) {
        std::fprintf(stderr, "not a usable iNES file: %s\n", error.c_str());
        return 1;
    }

    std::unique_ptr<Console> console = Console::create(std::move(image), error);
    if (!console) {
        std::fprintf(stderr, "cannot start cartridge: %s\n", error.c_str());
        return 1;
    }

    return opt.trace ? run_trace(*console, opt) : run_frames(*console, opt);
}
