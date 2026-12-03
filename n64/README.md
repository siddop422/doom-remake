# SIDD64 — Nintendo 64 Emulator

**Version 0.3.0 preview — native Windows x64 emulator.** SIDD64 is a C++20 desktop frontend that embeds the Mupen64Plus-Next Libretro core inside `SIDD64.exe`. After the first local core extraction, normal play does not need an internet connection or a separate core download.

## Windows downloads

The GitHub Actions release provides:

- **SIDD64.exe** — standalone self-contained application.
- **SIDD64-Setup-v0.3.0.exe** — per-user Windows installer with Start Menu and optional desktop shortcuts.
- **SIDD64-portable-win-x64.zip** — portable folder package. Keep `portable.flag` beside `SIDD64.exe`.

Installed copies store settings, saves, logs and firmware under `%LOCALAPPDATA%\SIDD64`. Portable copies store them under `PortableData` next to the executable. The uninstaller does not remove either location's user data.

## Emulation and offline operation

- Mupen64Plus-Next is embedded in the executable as a Windows resource.
- The core is extracted to a local cache on first launch and reused on later launches.
- The host uses OpenGL 3.3 core-profile hardware rendering and SDL3 audio when an audio device is available. Missing audio output does not block the video frontend from starting.
- No telemetry, ROM downloads, firmware downloads or online services are used during play.
- The build workflow fetches the official Windows x64 core at build time; the resulting release is self-contained.

## Cartridge and 64DD formats

Common N64 cartridge byte orders are detected and normalized:

| Extension | Handling |
|---|---|
| `.z64` | Big-endian |
| `.v64` | Byte-swapped |
| `.n64` | Word-swapped |
| `.bin`, `.u1` | Accepted only with a valid N64 cartridge header |
| `.r64`, `.rom` | Accepted with a valid N64 cartridge header |
| `.ndd` | 64DD disk data is passed to Mupen64Plus-Next |

The ROM reader enforces a 512 MiB safety limit. ZIP/7z/RAR archive extraction is not part of this build; extract an image before importing it.

### 64DD firmware

Only 64DD disk images need a compatible, user-supplied IPL. SIDD64 does not distribute copyrighted firmware.

For portable installs, put your legally obtained firmware at:

```text
SIDD64/
  PortableData/
    system/
      Mupen64plus/
        IPL.n64
```

For installed copies, use:

```text
%LOCALAPPDATA%\SIDD64\system\Mupen64plus\IPL.n64
```

The Library and Overview pages show whether the file is present and provide an **Open firmware folder** shortcut. A present file is not proof that its region or contents match a particular disk. A 64DD disk may also require its matching cartridge and region. Ordinary `.z64`, `.n64` and `.v64` cartridge games do not need 64DD firmware.

## Controls

| N64 input | Keyboard |
|---|---|
| Analog stick | W A S D |
| D-pad | Arrow keys |
| A / B | C / Z |
| C buttons | I J K L |
| Z trigger | Right Shift |
| L / R | Q / E |
| Start | Enter |

Up to four SDL-compatible gamepads are detected and assigned to controller ports in connection order. The keyboard is the Player 1 fallback when no gamepad is connected to port 1. Custom controller remapping and saved profiles are not included yet.

## Settings available in v0.3.0

- Window size presets from 960×600 through 1366×768.
- Host OpenGL VSync.
- Performance overlay with measured core FPS, per-frame core time and connected gamepad count.
- Audio output volume control.
- Core options exposed by the active Libretro core, with values saved to `settings.ini`.
- Four controller ports with automatic SDL gamepad detection.
- Save states in slots 1–10, with cartridge CRC checks before loading.
- A basic single-slot Libretro cheat-code entry and clear-cheats command.
- Local log viewer, Windows crash minidumps and a Copy Diagnostic Report command.

Save-state files are stored under `saves/states`. They use a SIDD64 header and the current cartridge CRCs to reject a state saved for another cartridge. The core must support Libretro serialization for the selected game.

## Diagnostics

The Logs & diagnostics page opens the local log and data folder or copies a diagnostic report to the clipboard. Startup, core loading, core log messages, firmware checks and game-launch failures are written locally. Windows unhandled exceptions create a minidump when that build option is enabled.

## Known limitations

- This is an early integration preview; compatibility is not guaranteed for every N64 title.
- A successful build or successful core initialization does not prove that a game boots correctly.
- Only the OpenGL 3.3 host hardware-rendering path is wired up. Vulkan and Direct3D presentation are not advertised.
- The core's own published legacy Libretro options are exposed; a separate curated settings editor is not present.
- Gamepad auto-assignment works for four ports, but remapping and profiles are not yet exposed.
- Save states use the core serialization API. Rewind is not implemented.
- Cheat entry is a basic one-slot UI, not a full cheat library/editor.
- CPU/RSP/RDP debugger panels, frame stepping, recording and netplay are not implemented.
- 64DD requires the correct user-supplied IPL and potentially a matching game cartridge/disk pair.

## Build from source

Requirements: Windows 10/11 x64, Visual Studio 2022 Build Tools with the C++ workload, CMake 3.25+ and Git. The first CMake configure downloads SDL3 and Dear ImGui sources.

```powershell
cmake -S n64 -B n64/build -A x64 -DSIDD64_CORE_PATH=C:/path/to/mupen64plus_next_libretro.dll
cmake --build n64/build --config Release --parallel
ctest --test-dir n64/build -C Release --output-on-failure
```

The official Libretro Windows x64 core is embedded into the executable during the release workflow. The core's GPL-2.0 license and the Libretro API notice are included in the release package. The corresponding source is present in the repository's third-party notices and links.

For build/diagnostics on a machine without a graphics display, `SIDD64.exe --self-test` verifies that the embedded core can be extracted and initialized. This mode does not launch the ImGui window or boot a game.

SIDD64 is an independent project and is not affiliated with or endorsed by Nintendo.
