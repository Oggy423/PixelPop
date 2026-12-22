// Minimal SDL2 frontend for the NES core.
//
//   pixelpop-nes-sdl <game.nes>
//
// Keys: arrows = D-pad, Z = A, X = B, Right Shift = Select, Enter = Start,
// Escape = quit. Battery-backed RAM is kept in <game.nes>.sav next to the ROM.

#include "pixelpop/nes/cartridge.hpp"
#include "pixelpop/nes/console.hpp"
#include "pixelpop/save/save_limits.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

using pixelpop::nes::Console;

constexpr int Scale = 3;
constexpr double FrameRate = 60.0988;  // NTSC NES.
constexpr int SampleRate = 48000;
// Audio is the clock: the emulator waits while more than this much is queued.
constexpr Uint32 MaxQueuedBytes = static_cast<Uint32>(SampleRate / 60 * 4 * sizeof(float));

bool read_file(const std::string& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    out.assign(data.begin(), data.end());
    return true;
}

bool write_file(const std::string& path, const std::vector<std::uint8_t>& data) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

// Loads the .sav file into PRG RAM, if there is one and it passes the limit.
void load_save(Console& console, const std::string& path) {
    std::vector<std::uint8_t> file;
    if (!read_file(path, file)) {
        return;  // No save yet.
    }
    const auto fit = pixelpop::save::fit_save(file, pixelpop::save::limits::NesBatteryRam,
                                              pixelpop::save::limits::NesBatteryRam);
    if (!fit.ok) {
        std::fprintf(stderr, "ignoring %s: %s\n", path.c_str(), fit.error.c_str());
        return;
    }
    auto& ram = console.save_ram();
    std::copy_n(fit.data.begin(), std::min(fit.data.size(), ram.size()), ram.begin());
}

std::uint8_t read_pad(const Uint8* keys) {
    std::uint8_t buttons = 0;
    if (keys[SDL_SCANCODE_Z]) buttons |= pixelpop::nes::pad::A;
    if (keys[SDL_SCANCODE_X]) buttons |= pixelpop::nes::pad::B;
    if (keys[SDL_SCANCODE_RSHIFT]) buttons |= pixelpop::nes::pad::Select;
    if (keys[SDL_SCANCODE_RETURN]) buttons |= pixelpop::nes::pad::Start;
    if (keys[SDL_SCANCODE_UP]) buttons |= pixelpop::nes::pad::Up;
    if (keys[SDL_SCANCODE_DOWN]) buttons |= pixelpop::nes::pad::Down;
    if (keys[SDL_SCANCODE_LEFT]) buttons |= pixelpop::nes::pad::Left;
    if (keys[SDL_SCANCODE_RIGHT]) buttons |= pixelpop::nes::pad::Right;
    return buttons;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <game.nes>\n", argv[0]);
        return 1;
    }
    const std::string rom_path = argv[1];
    const std::string save_path = rom_path + ".sav";

    std::vector<std::uint8_t> file;
    if (!read_file(rom_path, file)) {
        std::fprintf(stderr, "cannot read %s\n", rom_path.c_str());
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
    console->set_audio_sample_rate(SampleRate);
    load_save(*console, save_path);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow("PixelPop NES", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, 256 * Scale, 240 * Scale,
                                          SDL_WINDOW_SHOWN);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED) : nullptr;
    SDL_Texture* texture =
        renderer ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING,
                                     256, 240)
                 : nullptr;
    if (!texture) {
        std::fprintf(stderr, "cannot create window: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_AudioSpec want{};
    want.freq = SampleRate;
    want.format = AUDIO_F32SYS;
    want.channels = 1;
    want.samples = 512;
    const SDL_AudioDeviceID audio = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    if (audio != 0) {
        SDL_PauseAudioDevice(audio, 0);
    } else {
        std::fprintf(stderr, "no audio device (%s); running without sound\n", SDL_GetError());
    }

    std::vector<float> samples;
    bool running = true;
    while (running) {
        const Uint64 started = SDL_GetPerformanceCounter();

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT ||
                (event.type == SDL_KEYDOWN && event.key.keysym.scancode == SDL_SCANCODE_ESCAPE)) {
                running = false;
            }
        }
        if (!running) {
            break;
        }

        console->set_buttons(0, read_pad(SDL_GetKeyboardState(nullptr)));
        if (!console->run_frame()) {
            std::fprintf(stderr, "the CPU jammed (KIL opcode); stopping\n");
            break;
        }

        SDL_UpdateTexture(texture, nullptr, console->framebuffer(), 256 * sizeof(std::uint32_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);

        samples.clear();
        console->take_audio(samples);
        if (audio != 0) {
            SDL_QueueAudio(audio, samples.data(), static_cast<Uint32>(samples.size() * sizeof(float)));
            while (SDL_GetQueuedAudioSize(audio) > MaxQueuedBytes) {
                SDL_Delay(1);
            }
        } else {
            // Without audio, pace by the wall clock instead.
            const double elapsed = static_cast<double>(SDL_GetPerformanceCounter() - started) /
                                   static_cast<double>(SDL_GetPerformanceFrequency());
            const double remaining = 1.0 / FrameRate - elapsed;
            if (remaining > 0.0) {
                SDL_Delay(static_cast<Uint32>(remaining * 1000.0));
            }
        }
    }

    const auto& ram = console->save_ram();
    if (!ram.empty() && !write_file(save_path, ram)) {
        std::fprintf(stderr, "could not write %s\n", save_path.c_str());
    }

    if (audio != 0) {
        SDL_CloseAudioDevice(audio);
    }
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
