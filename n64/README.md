# SIDD64 — Nintendo 64 Emulator

**Status: self-contained integrated N64 core preview (Windows x64).** The Mupen64Plus-Next Libretro core is embedded inside `SIDD64.exe` as a Windows resource. The EXE extracts the core to a local cache on first launch; the user does not need a separate core folder or an internet connection.

## What is included

- Native Windows 10/11 x64 app, C++20 + Dear ImGui + SDL3.
- Bundled Mupen64Plus-Next core with N64 CPU, RSP, RDP/video, timing and audio emulation.
- OpenGL 3.3 core-profile rendering through the Libretro hardware-render API.
- SDL3 audio output.
- Keyboard controller mapping for Player 1.
- Portable mode, local settings, local save folder, rotating logs and Windows crash minidumps.
- ROM byte-order normalization for .z64 (big endian), .v64 (byte-swapped) and .n64 (word-swapped), plus header-validated .r64/.rom aliases.
- Standard cartridge extensions: .z64, .v64, .n64, .bin and .u1. The loader also accepts .r64 and .rom (and other non-archive names) when the file contains a valid N64 cartridge header.
- 64DD .ndd disk data is recognized and passed to the core. A compatible 64DD IPL firmware and the correct game/disk pairing may be required.

## Offline use

1. Download and extract `SIDD64-portable-win-x64.zip`, or run the standalone `SIDD64.exe`.
2. Open `SIDD64.exe`, choose **Add image**, select your own N64 game dump, then press **Play selected**.

The core is embedded in the EXE and extracted locally to `PortableData/cores` (portable mode) or the per-user SIDD64 data folder. During play, SIDD64 does not download cores, ROMs, firmware, artwork or updates and does not contact online services. The build workflow downloads the upstream core once and embeds it in the executable.

## Keyboard controls

| N64 input | Keyboard |
|---|---|
| Analog stick | W A S D |
| D-pad | Arrow keys |
| A / B | C / Z |
| C buttons | I J K L |
| Z trigger | Right Shift |
| L / R | Q / E |
| Start | Enter |

Only Player 1 keyboard controls are connected in this preview. Four-port controller support in the core does not yet mean SIDD64 has completed gamepad mapping or remapping.

## 64DD

Select an `.ndd` disk image like other content. The Mupen64Plus-Next core advertises 64DD support and uses the optional BIOS file `Mupen64plus/IPL.n64`. SIDD64 does not bundle copyrighted firmware. Place a legally obtained IPL at:

`PortableData/system/Mupen64plus/IPL.n64`

A disk image on its own is not necessarily a bootable game; the correct cartridge/disk pairing and region may be required.

## Current limitations

- This is an early core integration preview. We have not tested every N64 game or claimed full compatibility.
- OpenGL 3.3 is the only wired host rendering path in this build. Vulkan and Direct3D host backends are not connected.
- Save data produced by the core is stored locally. The dedicated SIDD64 UI for state slots, rewind and cheat management is still pending.
- Gamepad hot-plug/remapping, CPU/RSP/RDP debugger panels, achievements, recording and netplay are not implemented in the frontend yet.
- Core options currently use the upstream defaults; a dedicated settings editor is still pending.

## Build from source

Requirements: Windows 10/11 x64, Visual Studio 2022 Build Tools with C++ workload, CMake 3.25+ and Git. The first CMake configure fetches SDL3 and Dear ImGui sources.

```powershell
cmake -S n64 -B n64/build -A x64
cmake --build n64/build --config Release --parallel
ctest --test-dir n64/build -C Release --output-on-failure
```

To create the self-contained release EXE, download the Windows x64 Mupen64Plus-Next Libretro DLL from the official Libretro buildbot and pass it to CMake with `-DSIDD64_CORE_PATH=C:/path/to/mupen64plus_next_libretro.dll`. CMake embeds it into the executable resource section. This download is a build-time step, not a runtime dependency.

## Third-party notices

- Mupen64Plus-Next core: GPL-2.0; its license text is included as `MUPEN64PLUS-LICENSE.txt`.
- Libretro API header: MIT-style license; its notice is included in `LIBRETRO-API-LICENSE.txt`.
- Dear ImGui: MIT license.
- SDL3: zlib license.

No game ROMs, 64DD disks, IPL firmware, save files or copyrighted game data are included. SIDD64 is an independent project and is not affiliated with or endorsed by Nintendo.
