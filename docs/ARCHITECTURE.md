# Architecture

## Layout

- **`core/`** is the emulation core. Platform-independent C++17 built with CMake, no dependencies.
- **`composeApp/`, `iosApp/`** are the existing Kotlin Multiplatform app (library UI, file import, packaging). They do not run games yet.
- Planned: the app calls `core/` through a small C API. That means JNI on Android and desktop, and Kotlin/Native cinterop on iOS. A standalone desktop frontend (SDL, with CMake packaging) is also planned.

## Design rules

1. **The core does no I/O.** It never opens files, audio devices, windows or sockets. Frontends pass in ROM bytes and handle everything else.
2. **Bus accesses are cycle-accurate.** Every CPU cycle makes exactly one bus access, including the dummy reads and writes real chips make. A system can advance its video, audio and timers from inside `read()` and `write()`.
3. **Verify against public test suites, not our assumptions.** The CPU is checked against Klaus Dormann's 6502 functional test. Later systems will use Blargg's test ROMs and other published suites.
4. **One folder per system.** Each system gets its own CPU, memory map and cartridge code. Code is shared only where the hardware really is shared, for example the 6502 inside the NES.

## Reference projects

These were used for architecture ideas only. No code was copied.

- **mGBA** (MPL-2.0, Game Boy Advance). Platform-independent core kept separate from the Qt and SDL frontends. CMake build. Windows packages come from CPack (`cpack -G ZIP`). Linux uses `make install`. This is the model for PixelPop's desktop installs.
- **melonDS** (GPL-3.0, Nintendo DS). Frontend code sits in its own tree (`src/frontend/qt_sdl`). Its BUILD.md is a good reference for keeping the build steps short.
- **yuzu** (GPL-3.0, Nintendo Switch). In March 2024 the project shut down and agreed to pay Nintendo $2.4 million. Nintendo has kept filing takedowns against copies on GitHub. Citra (the 3DS emulator) was taken offline as part of that settlement, and Ryujinx (another Switch emulator) stopped after Nintendo legal pressure. PixelPop does not target Switch. The 3DS is in scope, so treat it as a legal risk too.

## Licensing

PixelPop is MIT-licensed. Everything in `core/` is written from scratch, from public
hardware documentation and test suites.

Do not copy code from mGBA (MPL-2.0), melonDS (GPL-3.0) or yuzu (GPL-3.0) into this repository.
Reusing any of their code would change the license obligations of the whole project. Decide
that deliberately first.
