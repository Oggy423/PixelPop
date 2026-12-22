# PixelPop emulation core

The platform-independent emulation code. It is C++17, built with CMake, has no
dependencies, and does no file, audio, window or network I/O in the library.
Frontends supply those. The optional tools and the SDL2 frontend are the only
code that touches files and windows.

## Status

| Component | State |
|---|---|
| MOS 6502 CPU (NES 2A03, NMOS variant) | Official and stable unofficial opcodes. Klaus functional test and nestest pass. |
| NES cartridge (iNES 1.0) | Parser. Mappers NROM (0), MMC1 (1), UxROM (2), CNROM (3), MMC3 (4). |
| NES PPU | Dot-level pipeline, sprites, sprite-0 hit, scrolling, MMC3 A12 clocking. |
| NES APU | Pulse, triangle, noise, DMC, frame counter, mixer. |
| NES console | Memory map, controllers, OAM and DMC DMA, NMI and IRQ lines, save RAM. |
| Save-size limits | 8 KiB for NES; GBA limit of 128 KiB plus RTC footer, not yet used by a GBA core. |
| Other systems | Not started. |

Unemulated: XAA ($8B) and LXA ($AB). Their results depend on a chip-specific
constant. They run as a 2-cycle no-op and set `unsupported_opcode_hit()`. The
other unstable stores (SHX, SHY, AHX, TAS) are implemented from the documented
formula.

## Build and test

```bash
cmake -S core -B core/build -DCMAKE_BUILD_TYPE=Release -DPIXELPOP_BUILD_TOOLS=ON
cmake --build core/build --parallel
ctest --test-dir core/build --output-on-failure
```

The unit tests cover the CPU, the APU, the mappers and the save limits (67
tests). `pixelpop-nes-sdl` is built only when SDL2 is installed.

## NES: running a game

```bash
core/build/pixelpop-nes-sdl path/to/game.nes
```

Keys: arrows for the D-pad, Z for A, X for B, Right Shift for Select, Enter for
Start, Escape to quit. Battery RAM is saved to `game.nes.sav` next to the ROM,
and refused if it is larger than 8 KiB.

## NES: conformance tests

The test ROMs are not in this repository. Download the `nes-test-roms`
collection (see [`docs/REFERENCES.md`](../docs/REFERENCES.md)), then:

```bash
# Headless: runs until a Blargg test reports, prints its text, and exits.
core/build/pixelpop-nes-runner path/to/rom.nes --frames 4000
core/build/pixelpop-nes-runner path/to/rom.nes --frames 4000 --ppm frame.ppm

# nestest: one line per instruction, to compare with nestest.log.
core/build/pixelpop-nes-runner nestest.nes --trace 8991
```

Blargg's protocol reports at `$6000`, so the runner stops as soon as a test
finishes. A result of `PASS` means status 0.

Results at 2026-12-22, from the final build:

| Suite | Result |
|---|---|
| nestest trace | All 8,991 lines match on PC, registers, status, SP and cycle count. `$02`/`$03` are 0. |
| Klaus 6502 functional test | Passes (30,646,177 instructions). |
| `instr_test-v5` official only, and 15 of 16 single groups | Pass. Group 03 fails on LXA. |
| `ppu_vbl_nmi` 01, 03, 04, 07, 09 | Pass. 02, 05, 06, 08, 10 fail (interrupt timing). |
| `cpu_interrupts_v2` | All fail (interrupt timing). |
| `mmc3_test_2` 1, 2, 5 | Pass. 3, 4, 6 fail. |
| `apu_test` 1, 2, 3, 7, 8 | Pass. 4, 5, 6 fail (frame-counter alignment). |
| `instr_test-v5/all_instrs` | Stops with a KIL jam at frame 336. Cause not found. |

Not verified: sprite-0 hit (`sprite_hit_tests_2005` reports on screen), real
games, and the NTSC palette values in `src/nes/palette.cpp`.

## CPU conformance test

Klaus Dormann's 6502 functional test is the standard check for an NMOS 6502. The
repository does not include it (it is GPL-3.0 and large). To run it:

1. Download `bin_files/6502_functional_test.bin` from
   <https://github.com/Klaus2m5/6502_65C02_functional_tests>.
2. Run:

```bash
core/build/pixelpop-klaus6502 path/to/6502_functional_test.bin
```

It prints `PASS` when the CPU reaches the success trap at `$3469`. A failure
prints the trap address. Look that address up in the test's `.lst` file to find
the failing check.

## Layout

```
include/pixelpop/cpu/   CPU interface and the MOS 6502
include/pixelpop/nes/   cartridge, mapper, PPU, APU, palette, console
include/pixelpop/save/  save-size limits
src/                    implementations, same layout as include/
tests/                  unit tests (small built-in harness, no dependencies)
tools/                  conformance runner, NES runner, SDL2 frontend
```

See [`docs/ARCHITECTURE.md`](../docs/ARCHITECTURE.md) for the design rules and
[`docs/ROADMAP.md`](../docs/ROADMAP.md) for what comes next.
