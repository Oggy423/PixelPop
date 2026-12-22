# PixelPop

PixelPop is an open-source, dark-purple, Delta-inspired game library for Android, iOS, Windows, and Linux.

## Current prototype

- Shared Compose Multiplatform interface.
- Game library with search and system grouping.
- Platform file picker for Android, iOS, Windows, and Linux.
- Recognizes common Nintendo game-file extensions for library organization.
- Android APK, Windows MSI, Linux DEB/RPM, and iOS Simulator app build workflows.

**This is a frontend/library prototype, not yet a functioning emulator.** Importing a file adds it to the library; game execution, save states, controller mapping, and emulator cores are not implemented yet. Imported game metadata is saved locally on each platform. The prototype stores file references and does not copy or redistribute game files. The app does not bundle or redistribute console firmware, BIOS files, keys, or games.

## Emulator core (in progress)

The platform-independent emulation core lives in [`core/`](core/README.md). It is C++17 built with CMake, with no dependencies. The MOS 6502 CPU passes Klaus Dormann's functional test and nestest. The NES core runs most of Blargg's test ROMs, but interrupt timing is still open and no commercial game has been run yet. There is a headless runner and an optional SDL2 frontend. Next are the rest of the NES timing fixes, then the other Nintendo systems up to the 3DS. See [`docs/ROADMAP.md`](docs/ROADMAP.md), [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) and [`docs/REFERENCES.md`](docs/REFERENCES.md).

```bash
cmake -S core -B core/build -DCMAKE_BUILD_TYPE=Release
cmake --build core/build --parallel
ctest --test-dir core/build --output-on-failure
```

## Build locally

Install JDK 17 and Gradle 8.14.3.

### Android
```bash
gradle :composeApp:assembleDebug
```

### Windows
Install WiX Toolset 3, then run:
```powershell
gradle :composeApp:packageMsi
```

### Linux
Install the required packaging tools, then run:
```bash
gradle :composeApp:packageDeb
# or
gradle :composeApp:packageRpm
```

### iOS
The Kotlin Multiplatform iOS framework and SwiftUI host live in `composeApp` and `iosApp`. The GitHub workflow builds an unsigned iOS Simulator app. A physical-device IPA/App Store release requires Apple signing certificates, provisioning profiles, and an Apple Developer account.

## GitHub downloads

Push a version tag such as `v0.2.0`. GitHub Actions builds platform packages and attaches supported artifacts to a GitHub Release. Simulator builds are for the iOS Simulator, not direct installation on an iPhone.

## Legal

PixelPop does not distribute game ROMs, copyrighted game assets, console firmware, BIOS files, encryption keys, or system software. Only import files you are legally entitled to use. Open-source licensing does not remove third-party copyright, trademark, or emulator-core license obligations.

## License

MIT. Third-party components retain their own licenses.
