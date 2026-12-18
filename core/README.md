# PixelPop emulation core

The platform-independent emulation code. It is C++17, built with CMake, has no
dependencies, and does no file, audio, window or network I/O. Frontends supply
those.

## Status

| Component | State |
|---|---|
| MOS 6502 CPU (NES 2A03 and original NMOS variant) | Official and stable unofficial opcodes. Passes Klaus Dormann's functional test. |
| NES PPU, APU, cartridge mappers | Not started |
| Other systems | Not started |

Unstable opcodes (XAA, LXA, AHX, SHX, SHY, TAS) are not emulated. They run as a
2-cycle no-op and set `unsupported_opcode_hit()`.

## Build and test

```bash
cmake -S core -B core/build -DCMAKE_BUILD_TYPE=Release
cmake --build core/build --parallel
ctest --test-dir core/build --output-on-failure
```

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
include/pixelpop/cpu/   public headers (the Bus interface and CPU)
src/cpu/                CPU implementations
tests/                  unit tests (small built-in harness, no dependencies)
tools/                  conformance runners
```

See [`docs/ARCHITECTURE.md`](../docs/ARCHITECTURE.md) for the design rules and
[`docs/ROADMAP.md`](../docs/ROADMAP.md) for what comes next.
