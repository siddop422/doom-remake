# SIDD64 engineering plan

## Current core integration

The Windows x64 frontend now hosts **Mupen64Plus-Next** through the Libretro API. Its Windows x64 core DLL is embedded inside `SIDD64.exe` as a Windows RCDATA resource, and extracted to a local cache on first launch. The runtime does not need internet access or a separate core folder.

The integration currently connects:
- N64 cartridge loading through a Libretro `retro_game_info` memory buffer.
- Libretro lifecycle, frame execution and input callbacks.
- OpenGL 3.3 core-profile hardware rendering, with the core's GLideN64 default path.
- N64 audio callbacks to an SDL3 audio stream.
- Local system and save directory callbacks.
- Keyboard input for Player 1.
- ROM and 64DD disk image byte loading.

The core source and core binary are third-party components. The repository includes the upstream GPL-2.0 license text for the bundled core and the MIT-style Libretro API header notice. The release workflow fetches the official prebuilt Windows x64 core at package-build time and includes it in the portable ZIP; there is no first-run download.

Reference information:
- https://github.com/libretro/mupen64plus-libretro-nx
- https://docs.libretro.com/library/mupen64plus/
- https://github.com/libretro/libretro-core-info/blob/master/mupen64plus_next_libretro.info

## Supported content

- Cartridge: `.z64`, `.v64`, `.n64`, `.bin`, `.u1`; recognized by valid N64 cartridge header.
- 64DD: `.ndd` disk bytes are passed to the core. A compatible `Mupen64plus/IPL.n64` BIOS may be needed. IPL and commercial disks/ROMs are never bundled.
- `.gb` Transfer Pak loading is not currently exposed through the SIDD64 frontend.

SIDD64 validates the N64 header and normalizes the three common cartridge byte orders to canonical big-endian before calling the core. This should not be confused with a guarantee that all commercial game dumps are supported.

## Current graphics boundary

The host creates an OpenGL 3.3 core context and satisfies the Libretro hardware-render callback. The current core's GLideN64 path renders directly through that context. Angrylion and ParaLLEl-RDP are components in the upstream core but SIDD64's frontend has not yet exposed renderer selection. Vulkan and Direct3D 11 are not wired to this build. They are not promised by the current graphics menu.

## Host architecture

```text
SIDD64 (C++20 / Dear ImGui / SDL3)
  ├── OpenGL 3.3 window and swap chain
  ├── N64Core: dynamic Libretro API host
  │     ├── Mupen64Plus-Next core DLL
  │     ├── CPU / RSP / RDP and device timing
  │     ├── GLideN64 / Angrylion / ParaLLEl-RDP core paths
  │     ├── local save/system paths
  │     └── video/audio/input callbacks
  ├── ROM header parser and byte-order normalizer
  ├── SDL3 audio stream and keyboard input
  └── portable settings / local logs / crash reports
```

## Remaining milestones

1. Verify the bundled upstream DLL on Windows CI, load its Libretro symbols, and validate host initialization.
2. Add keyboard/gamepad mapping for all four N64 ports and persistent controller profiles.
3. Add state slots, rewind and cheat-editor UI using the core API.
4. Add core-option UI for CPU core, RSP mode, aspect ratio, internal resolution, filtering, framebuffer and renderer options.
5. Add screenshots, performance metrics, debugger support and deterministic input recording.
6. Run compatibility tests with legally obtained homebrew and game dumps; publish per-title test evidence. Do not claim full compatibility based on a successful build.
7. Consider Vulkan/Direct3D presentation only when a tested Libretro hardware-context bridge is implemented.

## Package policy

The portable release includes the single self-contained executable (with the N64 core embedded), required notices, `portable.flag` and readme. Game images, 64DD IPL, saves, logs, crash dumps, shader caches and user texture packs are external data. CI records the extracted size and enforces the current 20 MiB package ceiling; this cap must never be met by deleting emulation code or silently reducing accuracy.
