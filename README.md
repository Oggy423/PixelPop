# PixelPop

PixelPop is an open-source, dark-purple game-library app for Android and Windows. The first milestone establishes the cross-platform app shell, build pipeline, and download workflow.

> **Important:** This starter does not emulate games yet and does not include games, console firmware, BIOS files, keys, or copyrighted assets. Emulator cores and legally appropriate integrations must be added separately.

## Supported build targets

- Android: debug APK (first installable development build)
- Windows: MSI installer
- Source: this repository

## Build locally

Install JDK 17 and Gradle 8.14.3.

### Android
```bash
gradle :composeApp:assembleDebug
```
APK: `composeApp/build/outputs/apk/debug/composeApp-debug.apk`

### Windows
Install WiX Toolset 3, then run:
```powershell
gradle :composeApp:packageMsi
```
Installer: `composeApp/build/compose/binaries/main/msi/`

## GitHub downloads

Push a version tag such as `v0.1.0`. GitHub Actions builds Android and Windows packages and attaches them to a GitHub Release. Builds from ordinary branch pushes are available under the repository's **Actions** tab.

## Project status

This is the initial application shell. The library currently shows an empty state. No emulator core is bundled.

## Legal and safety

Only use game files and system components you are legally entitled to use. PixelPop does not distribute copyrighted games, firmware, BIOS files, encryption keys, or console system software. Open-source licensing does not remove third-party copyright or trademark obligations.

## License

MIT. See [LICENSE](LICENSE). Third-party dependencies retain their own licenses.
