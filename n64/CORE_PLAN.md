# SIDD64 engineering plan

## Core selection

The preferred foundation is the Nintendo 64 subsystem of ares, subject to a focused integration spike before source is vendored or copied. ares is a C++ multi-system emulator with an ISC license in its project README. Its N64 system source enumerates Nintendo 64 NTSC, Nintendo 64 PAL, and Nintendo 64DD NTSC-U / NTSC-J / NTSC-DEV systems. The system implementation exposes a recompiler option and conditionally compiled Vulkan GPU acceleration / internal upscaling.

References:
- https://github.com/ares-emulator/ares
- https://github.com/ares-emulator/ares/blob/master/ares/n64/system/system.cpp
- https://ares-emu.net/compatibility/nintendo-nintendo-64dd

This is a core-selection decision, **not a claim that ares has already been embedded in SIDD64**. Ares uses host abstractions and supporting libraries such as nall and ruby. The integration spike must prove that the N64 subsystem can be built as a separately hosted component with audio, video, input, save and timing callbacks. Preserve all upstream notices and licenses for any reused source.

Mupen64Plus remains a compatibility and plugin-architecture reference. Its upstream README says the core package alone is not a complete emulator and needs graphics, sound, input and RSP plugins plus a frontend. Its upstream LICENSES file says the core is GPL-2.0. Any decision to link it requires a license review for the full application and all plugins.

## Target architecture

~~~text
SIDD64 (C++20 host, Dear ImGui)
  ├── Desktop shell: SDL3 window, gamepad enumeration, native dialogs
  ├── App services: settings, library, profiles, local logs, minidumps
  ├── Core boundary: IN64Core
  │     ├── N64 CPU / R4300i + FPU + TLB + exceptions
  │     ├── RSP / vector unit / DMA
  │     ├── RDP / rasterization / texture pipeline
  │     ├── VI / AI / PI / SI / RI / MI / PIF
  │     ├── Cartridge / CIC / save devices
  │     └── Optional 64DD / IPL / disk controller
  ├── Output boundaries
  │     ├── Vulkan: optional accelerated N64 RDP path when supported by core
  │     ├── OpenGL: desktop output / presentation adapter
  │     ├── Direct3D 11: desktop output / presentation adapter
  │     └── Software: CPU-rendered output fallback
  ├── Audio: N64 AI samples -> resampler -> SDL audio stream
  ├── Input: keyboard / gamepads -> four N64 controller ports
  └── Tooling: save-state codec, rewind ring, cheats, debugger,
               frame timing, capture, netplay and crash diagnostics
~~~

Do not confuse a desktop presentation API with an N64 RDP implementation. OpenGL and Direct3D 11 can present frames produced by the core; they are not automatically accurate N64 graphics renderers. Vulkan acceleration must be integrated at the RDP/RSP boundary if the selected core supports it. Software rendering is the compatibility fallback.

## Core boundary contract

The host must not include N64 implementation headers in UI code. Define an adapter with:
- initialize(CoreHostCallbacks, CoreConfig) -> Result
- load_cartridge(normalized_rom_bytes, optional_save_device) -> Result
- attach_64dd(optional_disk_image, optional_ipl) -> Result
- run_frame() -> FrameResult
- pause(), reset(), shutdown()
- serialize_state() and unserialize_state()
- set_controller(port, ControllerState) for ports 0–3
- set_option(key, value) with validation and per-game overrides
- debug_snapshot() only when debugger support is built.

The core owns emulated hardware timing. Never skip RDP, DMA, AI, SI or other device events to manufacture higher FPS.

## Graphics settings

Expose independent settings and store them per game:
- Output backend: Automatic, Vulkan, OpenGL, Direct3D 11, Software.
- Accuracy preset: Compatibility, Balanced, Accuracy.
- Internal resolution / RDP scaling where supported by the core.
- Output resolution and window scale.
- Integer scaling and aspect ratio: 4:3, 16:9 hack, stretch, custom.
- VSync, frame pacing, frame limiter and audio sync.
- Texture filtering, anisotropic filtering, anti-aliasing only where implemented.
- Shader preset and user texture-pack path; do not bundle texture packs.
- VI filtering, deinterlacing and framebuffer options where the core exposes them.
- Per-title compatibility overrides with import/export.

Every option must show its effective value, whether it is core-accurate or a presentation enhancement, and whether it requires a restart.

## Emulation systems

- R4300i CPU: interpreter/reference path first; validated dynamic recompiler for supported architectures; exceptions, TLB, FPU, alignment and delay-slot behavior.
- RSP: scalar/vector arithmetic, DMA, SP status, task dispatch, audio and display-list task handling.
- RDP: command processor, coverage, spans, blending, depth, texture sampling, combiner, framebuffer and VI scanout.
- Device timing: deterministic event scheduler with explicit deadlines and stable same-cycle ordering.
- Memory: cartridge ROM, RDRAM, DMEM/IMEM, SP registers, MI/VI/AI/PI/SI/RI, PIF ROM/RAM and cartridge save memory.
- Save devices: EEPROM 4K/16K, SRAM, FlashRAM, Controller Pak and per-title persistence rules.
- Regional timing: NTSC and PAL profiles. Region detection must not guess unsupported timing.
- 64DD: disk geometry, IPL integration, disk swaps, drive registers, motor/seek timing, disk save areas and expansion-disk pairings.

## User-facing feature requirements

### Library
- Recursive folder scan with extension filters and safe cancellation.
- .z64, .v64, .n64, .ndd; archive support only after secure path-traversal-resistant extraction.
- Header metadata, region, byte order, CRCs, file size and optional database identity.
- Search, sort, favorites, playlists, recent items, duplicate detection and missing-file handling.
- No automatically downloaded cover art; use vector placeholders unless the user supplies artwork.

### Saves and rewind
- Core-native deterministic snapshot serialization.
- Multiple named slots, labels and timestamps.
- Atomic writes using temp file + rename; backups before overwrite.
- Battery-save journaling and recovery after interrupted writes.
- Rewind ring with configurable seconds, compression and memory budget; reduce depth on low-memory systems.
- State compatibility ID includes core version, ROM hash, region and options.

### Controllers
- Four N64 controller ports.
- Keyboard, XInput and SDL GameController / DirectInput-compatible devices.
- Hot-plug, remapping, per-game profiles, deadzones, axis inversion and rumble where supported.
- N64 analog stick range/deadzone, digital C-buttons and accessory selection.
- Controller Pak / Transfer Pak only where real emulation exists.

### Debugger and diagnostics
- CPU registers, COP0, FPU, TLB, PC, disassembly and call stack.
- RSP scalar/vector registers and DMA queue.
- RDP command trace and framebuffer/texture inspection.
- Memory viewer, read/write breakpoints, execution breakpoints, frame advance and trace capture.
- Thread-safe structured local logs, rotating logs, crash dumps and redacted diagnostic bundles.
- Local-only by default; no automatic upload or telemetry.

### Additional features
- Cheat search and GameShark-style code support with validation.
- Local achievements first; third-party achievement provider only after API/account policy is designed.
- Screenshots and video capture from final output.
- Deterministic input recording and playback.
- Netplay only after deterministic scheduling and state synchronization pass tests. Rollback is a later milestone, not a placeholder checkbox.
- Performance overlay: emulated VI rate, host FPS, CPU/RSP/RDP time, audio underruns, dropped presents, pacing and memory use.

## Performance and size policy

Hard release target: <= 20 MiB extracted package for the base Windows x64 build. Measure it in CI. Excluded: user ROMs, disks, saves, logs, crash dumps, shader caches, custom texture packs and system graphics drivers.

Use release LTO, dead-code elimination and stripped symbols; avoid Electron, WebView, bundled browser, large UI frameworks, image packs and runtime downloads. Keep optional renderers/debugging tools behind build flags or separate modules if required. Do not remove hardware emulation or accuracy to satisfy the size gate. CI must publish a size report and fail when the portable runtime package is too large.

The 20 MiB target is aggressive and must be validated after core and renderer integration. No exact binary size is promised at this stage.

## Milestones and exit criteria

1. Frontend foundation (this branch): app launches, navigates, validates N64 headers, stores portable settings, writes logs and creates Windows crash dumps.
2. Core integration spike: build only the N64 subsystem, prove host callbacks, verify NTSC/PAL and 64DD selection, and document upstream notices.
3. First boot: execute known public-domain homebrew test ROMs, render a frame, produce audio and accept controller input. Never commit commercial ROMs to Git.
4. Compatibility: CPU/RSP/RDP/device timing tests; test user-owned game dumps. Publish per-title results with exact core revision and backend.
5. State and tooling: save devices, save states, rewind, cheats, debugger, profiles, capture and performance overlay.
6. Online / release: achievements, deterministic netplay, crash recovery, portable ZIP, reproducible Windows CI and release notes.

## Acceptance gates

A feature is complete only when implemented, tested and persisted where applicable. A visible control with no effect is a bug. Never label frontend FPS as emulation speed. Never claim 100% compatibility or cycle accuracy without measurements and test evidence.
