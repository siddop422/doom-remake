# SIDD64 — Nintendo 64 Emulator

**Status: frontend foundation / emulator core integration pending.** This branch starts an N64 project alongside the existing SIDD PSX project. It does not yet boot N64 games.

## Implemented in this milestone

- Native Windows 10/11 x64 shell using C++20, Dear ImGui and SDL3.
- Premium dark vector-only interface; no embedded image assets.
- Game library page and native Windows image picker.
- Cartridge header detection for big-endian .z64, byte-swapped .v64 and word-swapped .n64 files.
- Byte-order normalization and title, region, CRC1 and CRC2 extraction.
- Basic .ndd disk-image recognition.
- Portable mode with a marker file, local settings, bounded logs and Windows minidump crash reports.
- CMake build and Windows GitHub Actions workflow.

**ROM validation is not emulation.** This first milestone can inspect an image, but it cannot run games yet. Video/audio emulation, controller protocol, save states, rewind, cheats, achievements, debugger, netplay and recording remain disabled until a real N64 core is integrated and tested.

## Build

Requirements: Windows 10/11 x64, Visual Studio 2022 Build Tools with the C++ workload, CMake 3.25+, Git, and an internet connection for the first dependency fetch.

~~~powershell
cmake -S n64 -B n64/build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build n64/build --config Release --parallel
~~~

The executable is written to n64/build/out/SIDD64.exe (Visual Studio may add a configuration subdirectory).

No ROM, 64DD disk, IPL/firmware, copyrighted game data, images, texture packs or shaders are bundled.

## Portable data

Copy SIDD64.exe and portable.flag into one folder. On first run, the app creates PortableData with settings.ini, logs/sidd64.log and crash-reports/*.dmp. Without portable.flag, data is stored under %LOCALAPPDATA%\\SIDD64.

## Size target

Release goal: 20 MiB maximum for the extracted application package. This is a measured release gate, not an assumed result. CI reports the package size and fails if the configured package exceeds 20 MiB. If the full core or selected graphics modules exceed the limit, optional backends must be separate modules; emulation accuracy must not be removed just to satisfy the number.

SDL3 and Dear ImGui are fetched at build time and linked into the app. Graphics drivers and Vulkan runtime are system-provided. ROMs, disk images, saves, logs, crash dumps, caches and texture packs are external user data.

See CORE_PLAN.md for the core architecture, feature map and release acceptance criteria.
