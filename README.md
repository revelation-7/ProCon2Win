# ProCon2Win

Nintendo Switch 2 Pro Controller → virtual DS4 / Xbox 360 gamepad for Windows.

USB wired. Free. Open source.

## Why?

The NS2 Pro Controller has a high-quality gyroscope and HD rumble, but getting
those features through to PC games is surprisingly hard.

| Solution | Input | DS4 output | DS4 gyro | Rumble | Price |
|----------|-------|:----------:|:--------:|:------:|-------|
| **ProCon2Win** | NS2 Pro | ✅ | ✅ native IMU | ✅ | Free |
| Steam Input | NS2 Pro | ❌ (XInput) | via Steam API | ✅ | Free |
| reWASD | NS2 Pro | ✅ | ✅ | ❌ | Paid |
| DS4Windows | DS4/DualSense | ✅ | ✅ | ✅ | Free |

**Steam Input** translates NS2 Pro gyro into mouse or joystick deflection —
fine for aiming, but games that use *DS4 native motion* (RE4, Helldivers 2,
Death Stranding 2) never see the raw IMU data.

**reWASD** supports DS4 output and gyro but is paid and does not yet forward rumble for Switch 2 devices.

**DS4Windows** is the gold standard for DS4→DS4 passthrough, but it doesn't
accept NS2 Pro as an input device at all.

ProCon2Win is purpose-built for NS2 Pro: full DS4 IMU passthrough, rumble
forwarding, and button remapping — free and open source.

## Features

- **DS4 emulation** — gyroscope + accelerometer passthrough (raw IMU, not mouse conversion)
- **Xbox 360 emulation** — broad compatibility
- **Rumble** — game rumble forwarded to NS2 Pro
- **Button remapping** — per-output remap tables, swap AB/XY
- **Stick deadzone** — adjustable per-stick
- **Rumble multiplier** — scale game rumble intensity
- **System tray** — close to tray, proxy keeps running
- **Single instance** — launching again brings the existing window to front
- **Portable config** — `procon2win.ini` alongside the exe

## Screenshots

<table>
  <tr>
    <td><img src="docs/screenshots/01-dashboard.jpg"></td>
    <td><img src="docs/screenshots/02-proxy.jpg"></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/03-config.jpg"></td>
    <td><img src="docs/screenshots/04-settings.jpg"></td>
  </tr>
</table>

## Requirements

- Windows 10 / 11 (64-bit)
- [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases) driver installed
- NS2 Pro Controller connected via USB

## Quick Start

1. Install ViGEmBus: download and run the installer from the link above.
2. Download `ProCon2Win-v1.0.0-portable.zip` from [Releases](https://github.com/revelation-7/ProCon2Win/releases).
3. Extract anywhere. Connect your controller via USB.
4. Run `procon2win.exe`. Proxy starts automatically.

## Building

### Prerequisites

- **Visual Studio 2022** (Build Tools are sufficient) with C++ desktop workload
- **CMake** 3.16+
- **Git**

### 1. Clone

```powershell
git clone https://github.com/revelation-7/ProCon2Win.git
cd ProCon2Win
```

Also clone ViGEmClient alongside it:

```powershell
cd ..
git clone https://github.com/nefarius/ViGEmClient.git
cd ProCon2Win
```

Your directory layout:

```
some-parent/
├── ProCon2Win/       ← you are here
└── ViGEmClient/
```

### 2. Install libusb via vcpkg

Anywhere outside the project directories:

```powershell
git clone https://github.com/microsoft/vcpkg.git
cd vcpkg
.\bootstrap-vcpkg.bat
.\vcpkg integrate install
.\vcpkg install libusb:x64-windows
```

Set the environment variable so CMake can locate vcpkg packages:

```powershell
$env:VCPKG_ROOT = "C:\path\to\vcpkg"
```

### 3. Build ViGEmClient

```powershell
cd ..\ViGEmClient
cmake -B build -A x64
cmake --build build --config Release
```

This produces `build\Release\ViGEmClient.lib`.

### 4. Build ProCon2Win

```powershell
cd ..\ProCon2Win
cmake -B build -A x64
cmake --build build --config Release
```

### Output

```
build\Release\
├── procon2win.exe              # GUI application
├── procon2win-cli-proxy.exe    # Headless proxy
├── procon2win-cli-test.exe     # Console dashboard
├── procon2win-cli-config.exe   # Interactive remap tool
└── libusb-1.0.dll              # USB library (required alongside exe)
```

## Architecture

```
src/
├── engine/         — main loop (poll → remap → ViGEmBus), Windows only
├── gui/            — Dear ImGui desktop app
└── cli/            — headless proxy + dashboard + config tools
libs/
├── ns2input/       — NS2 Pro USB protocol (cross-platform C)
├── ns2map/         — DS4 / Xbox 360 output mapping (cross-platform C)
├── config/         — key=value configuration (cross-platform C)
└── imgui/          — Dear ImGui source (vendored)
```

## License

ProCon2Win is licensed under [MIT](LICENSE).

Third-party components: see [CREDITS.md](CREDITS.md).

## Disclaimer

ProCon2Win is not affiliated with or endorsed by Nintendo Co., Ltd.
"Nintendo Switch" is a trademark of Nintendo.
