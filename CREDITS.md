# Credits

ProCon2Win uses the following open-source projects.

## SDL2 — NS2 Pro Controller protocol

- **What**: Reverse-engineered NS2 Pro Controller USB protocol.
- **Source**: `SDL_hidapi_switch2.c` (Valve Corporation, zlib license)
- **How used**: Protocol logic (init, input parsing, calibration, rumble, IMU)
  ported from SDL into `libs/ns2input/`, a standalone C library with no SDL dependency.
- **License**: [zlib](https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt)

## ViGEmBus & ViGEmClient — Virtual gamepad driver

- **What**: A Windows kernel driver that creates virtual Xbox 360 and DualShock 4
  gamepad devices, plus a C client library to control them.
- **Source**: [ViGEmBus](https://github.com/nefarius/ViGEmBus) and
  [ViGEmClient](https://github.com/nefarius/ViGEmClient) (Nefarius Software Solutions, MIT license)
- **How used**: ViGEmBus driver must be installed separately by the user.
  ViGEmClient is compiled as a static library and linked into `engine.lib`,
  which calls its API to create/update/remove virtual controllers.
- **License**: [MIT](https://github.com/nefarius/ViGEmClient/blob/master/LICENSE)

## Dear ImGui — GUI framework

- **What**: An immediate-mode graphical user interface library for C++.
- **Source**: [ocornut/imgui](https://github.com/ocornut/imgui) (Omar Cornut, MIT license)
- **How used**: Vendored source at `libs/imgui/`. Compiled and linked directly into
  `procon2win.exe`. Uses the D3D11 + Win32 backends.
- **License**: [MIT](https://github.com/ocornut/imgui/blob/master/LICENSE.txt)

## libusb — USB device access

- **What**: A cross-platform library for USB device access.
- **Source**: [libusb.info](https://libusb.info/) (LGPL 2.1)
- **How used**: Dynamically linked (`libusb-1.0.dll`). `ns2input.lib` calls libusb
  to enumerate USB devices, claim interfaces, and perform bulk/interrupt transfers.
  Users may replace the DLL with any compatible build.
- **License**: [LGPL 2.1](https://github.com/libusb/libusb/blob/master/COPYING)
