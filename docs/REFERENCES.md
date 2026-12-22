# References

The sources behind the emulator core, grouped by what they were used for. Where
a page was only reachable through a mirror, the mirror is listed as found.

## NES hardware and timing

- NESdev Wiki, *Emulator tests*: https://www.nesdev.org/wiki/Emulator_tests
- NESdev Wiki, *Timing*: https://nesdev.org/wiki/Timing
- NESdev forum, sprite-0 hit timing: https://forums.nesdev.org/viewtopic.php?p=160342
- NESdev forum, MMC3 IRQ counter timing (3-cycle adjustment): https://nesdev.nes.science/f3/t1334.xhtml
- NESdev forum, MMC3 A12 edge filtering: https://nesdev.nes.science/f9/t7633.xhtml

The NESdev wiki itself returned HTTP 403 from the build environment, so the
pages above were read through the forum mirror and search results. The NTSC
2C02 palette in `core/src/nes/palette.cpp` was written from memory of the common
table and has not been checked against a source. Treat its colours as unverified.

## Test ROMs

- Blargg's CPU, PPU and APU tests, and the instruction tests `instr_test-v5`,
  distributed in the `nes-test-roms` collection: https://github.com/christopherpow/nes-test-roms
- Klaus Dormann's 6502 functional test (GPL-3.0): https://github.com/Klaus2m5/6502_65C02_functional_tests
- nestest, with its reference trace `nestest.log`, from the same collection.

The test ROMs and the Klaus binary are not committed to this repository. See
`core/README.md` for how to run them.

## Community discussion (emulator development)

These were found through search. Reddit pages are linked through redlib mirrors.

- r/EmuDev, "Finally finished my NES emulator": https://redlib.ssps.io/r/EmuDev/comments/1kunqlj/finally_finished_my_nes_emulator/mu51pzd/?context=3
- r/EmuDev, "Steps to emulate a NES emulator": https://axebps-redlib.hf.space/r/EmuDev/comments/15kfmus/steps_to_emulate_a_nes_emulator

## Save sizes (Game Boy Advance, for the planned save limit)

- Save chip sizes and the RTC footer: https://zork.net/~st/jottings/GBA_saves.html
- EEPROM sizes: https://densinh.github.io/DenSinH/emulation/2021/02/01/gba-eeprom.html
- mGBA forum, save-type discussion: https://forums.mgba.io/showthread.php?tid=5570
- mGBA issue #883 (64 KiB SRAM): https://mgba.io/i/883
- mGBA changelog: https://git.birabittoh.duckdns.org/mgba.git/blob/d620faba0a106abd916e1a909492d3a28853b70b/CHANGES
- mGBA forum thread on save handling: https://forums.mgba.io/showthread.php?tid=5795

Documented GBA save sizes are 32 KiB (SRAM), 64 KiB and 128 KiB (flash), and
512 B and 8 KiB (EEPROM). An RTC footer of 16 bytes is appended to some
128 KiB saves. No source was found for a **129 KB** limit. `save_limits.hpp`
uses 128 KiB plus the 16-byte footer, and the number is one constant if a
different limit is confirmed.
