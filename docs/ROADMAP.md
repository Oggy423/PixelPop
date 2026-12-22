# Roadmap

Scope: Nintendo consoles from the NES through the 3DS, as requested. Each system is a separate phase.
Phases are ordered by difficulty. Earlier phases give working games sooner and teach the techniques the later ones need.

"Working" means the system's commercial games run from start to finish, with sound, saves and input. Each phase counts as done only when it passes its tests and a list of games we agree on.

| # | Phase | Hardware | Status |
|---|---|---|---|
| 0 | Repo scaffold, CMake build, CI | — | Done |
| 1 | 6502 CPU | MOS 6502 / Ricoh 2A03 | Done for NES. Klaus and nestest pass. XAA and LXA not emulated. |
| 2 | NES / Famicom | 2A03 + PPU + APU + mappers | In progress. Most test ROMs pass; interrupt timing open. No commercial game run yet. |
| 3 | Game Boy and Game Boy Color | Sharp LR35902 | Not started |
| 4 | Super Nintendo | 65C816 + PPU + SPC700/DSP | Not started |
| 5 | Game Boy Advance | ARM7TDMI + PPU + DMA | Not started |
| 6 | Nintendo 64 | VR4300 (MIPS) + RSP + RDP | Not started |
| 7 | Nintendo DS | ARM9 + ARM7, dual screens, 3D GPU | Not started |
| 8 | GameCube and Wii | Gekko / Broadway (PowerPC) + GPUs | Not started |
| 9 | Nintendo 3DS | ARM11 + ARM9 + PICA200 GPU | Not started |

## Phase details

### 2. NES / Famicom
- PPU: background and sprite rendering, scrolling, sprite-0 hit, accurate timing for the games that depend on it.
- APU: pulse, triangle, noise, DMC, frame counter.
- Mappers: NROM (0), MMC1 (1), UxROM (2), CNROM (3), MMC3 (4). Together these cover most licensed games.
- iNES and NES 2.0 ROM headers, battery saves, controllers.
- Tests: Blargg's CPU, PPU and APU test ROMs, then real games.

Status, 2026-12-22 (branch `emulator-core-6502`):

- Done: CPU (nestest trace matches all 8,991 lines; Klaus test passes), iNES parser, the five mappers, PPU with the dot-level pipeline, APU, console with OAM and DMC DMA, save-size limit (`core/src/save`), headless runner and an optional SDL2 frontend.
- Blargg ROMs: 29 pass and 20 fail. Passing: `instr_test-v5` official-only and 15 of 16 single groups (the other fails on LXA), `ppu_vbl_nmi` 01, 03, 04, 07, 09, MMC3 1, 2 and 5, APU 1, 2, 3, 7 and 8.
- Open: interrupt polling timing (`cpu_interrupts_v2` and `ppu_vbl_nmi` 02, 05, 06, 08, 10). APU frame-counter alignment (`apu_test` 4, 5, 6). MMC3 A12 corner cases (`mmc3_test_2` 3, 4, 6). `instr_test-v5/all_instrs` stops with a KIL jam at frame 336, cause not found.
- Not verified: sprite-0 hit (`sprite_hit_tests_2005`, which reports on screen), real games, and the NTSC palette values.
- Sources are in [`docs/REFERENCES.md`](REFERENCES.md).

### 3. Game Boy and Game Boy Color
- LR35902 CPU, LCD, timers, APU.
- MBC1, MBC3, MBC5 mappers, with real-time clock for MBC3.
- Game Boy Color: CGB palettes, double speed, VRAM and WRAM banking.
- Link cable comes later.

### 4. Super Nintendo
- 65C816 CPU (16-bit mode, banking).
- PPU with Mode 7 and the window and colour-math effects.
- SPC700 audio CPU and its DSP. Audio runs on its own clock.
- Coprocessor chips (Super FX, SA-1, DSP-1) come later, one at a time.

### 5. Game Boy Advance
- ARM7TDMI with ARM and Thumb instruction sets.
- Tile and bitmap modes, sprites, blending, DMA, timers.
- Audio: direct sound channels plus the Game Boy sound block.

### 6. Nintendo 64
- VR4300 CPU (MIPS III), RSP (vector co-processor, audio and geometry), RDP (rasteriser).
- Rendering needs a GPU backend in the frontend (OpenGL or Vulkan). The RDP command stream is decoded in the core.
- This is where emulation first needs a real graphics layer.

### 7. Nintendo DS
- ARM946E-S (ARM9) and ARM7TDMI, with separate memory maps.
- Two 2D engines for the two screens, a 3D GPU, touch input, microphone.
- Wi-Fi and firmware dumps come later.

### 8. GameCube and Wii
- Gekko and Broadway (PowerPC 750-class), with the Flipper and Hollywood chips.
- Full 3D rendering, DVD/disc images, and the Wii's Wii Remote and sensor bar.
- Requires a lot of work per game. Expect it to take many contributors.

### 9. Nintendo 3DS
- ARM11 application CPU, ARM9 low-level processor, PICA200 GPU, DSP.
- Stereoscopic 3D output.
- Encrypted game images need keys from a console you own. The core will not include them.
- Legal risk is high (see [ARCHITECTURE.md](ARCHITECTURE.md#reference-projects)).

## Not on the list

- Virtual Boy (1995). Small and simple, and it could slot in before phase 3.
- Wii U and Switch. Wii U is newer than the 3DS. Switch is excluded (see ARCHITECTURE.md).

## Frontend milestones

- **Desktop app**: SDL-based frontend, CMake install rules, and packaging through CPack (ZIP for Windows, DEB and RPM for Linux). This follows mGBA's approach.
- **Mobile**: connect `core/` to the existing Kotlin app through JNI (Android) and cinterop (iOS).
- **Settings**: controller mapping, save states, video filters, and per-game options.

## Realistic expectations

- Phases 1 to 3 are a few months of work each for one person.
- Phases 6 to 9 each take years of work, usually with several contributors. The 3DS also needs keys that a user must supply.
- Each system is much more work than its CPU suggests. The CPU is the easy part: video, audio and timing make up most of the code.
