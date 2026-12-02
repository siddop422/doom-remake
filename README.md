# SIDD PSX

**A native Windows PlayStation 1 emulator desktop application written in Rust. No browser, HTML, WebAssembly, Electron, WebView or .NET.**

SIDD PSX uses a locally maintained, patched copy of the open-source [StarPSX](https://github.com/kaezrr/starpsx) Rust emulation core by Anjishnu Banerjee and contributors. The desktop application, integration, branding and performance work are by **Sidd**, with development assistance from **ChatGPT**.

## Download

Open the [GitHub Releases page](https://github.com/siddop422/doom-remake/releases). Each Windows release provides three choices:

- **Portable folder ZIP** — the complete app folder, documents and licenses in one compressed archive. Extract the whole folder and run `SIDD-PSX.exe` from inside it.
- **Windows installer** — a normal per-user setup with Start Menu and optional desktop shortcuts.
- **Standalone EXE** — the smallest direct launch option; it is also included inside the other two packages.

The portable folder includes a `portable.flag` marker. Keep that file beside `SIDD-PSX.exe`: it tells SIDD PSX to store settings, controller mappings, memory-card data and logs in the adjacent `PortableData` folder instead of the Windows user profile. The installer does not include this marker, so installed copies store data in `%LOCALAPPDATA%\\SIDD PSX`. BIOS and commercial game files are never bundled.

## First launch

1. Open **System → Load BIOS…** and select a legally dumped 512 KiB PlayStation BIOS.
2. Choose **System → Load Game…** and open one of your own PS1 games.
3. For multi-track discs, select the `.cue` file with its referenced track files in the same folder. Single-file raw `.bin` / `.img` / `.mdf` images and 2048-byte `.iso` images are supported. ISO sectors are wrapped into raw CD sectors before loading.
4. Use **Settings → Low-power display** only when you need to reduce frontend uploads; it does not skip emulated hardware frames. The frame-rate cap is configurable from 1 to 1000 FPS, or set to **Uncapped**. Ctrl+F4 toggles 60 FPS and uncapped pacing.

The BIOS and commercial game files are not included.

## Display and performance controls

Open **Settings → Display & Performance…** to change the desktop window size, preserve the game's output aspect ratio, enable integer pixel scaling, choose the desktop output renderer (OpenGL or Vulkan via WGPU, with a Direct3D 12 fallback on Windows), toggle VSync, prioritize the Windows emulation thread, set a custom 1–1000 FPS cap or uncapped mode, and inspect core/texture-upload timings plus dropped presentation frames. Settings are saved in `%LOCALAPPDATA%\SIDD PSX\settings.ini`. Graphics renderer and VSync changes require restarting the app. **OpenGL/Vulkan here are desktop presentation backends, not alternate PS1 hardware renderers.**

Normal presentation is now the default: low-power mode is OFF at first launch, so the frontend no longer silently displays only every other frame. The performance meter reports last and average core-frame time, estimated maximum core FPS, frontend texture-upload time and dropped presentation frames. A 60 FPS cap needs the core to finish each frame in about 16.67 ms or less. Uncapped mode removes the wall-clock wait but does not make the MIPS interpreter execute faster.

**Important:** these are desktop output-size/scaling controls. The emulator still uses the PS1's native framebuffer; true 2×/4× internal 3D upscaling needs a different GPU renderer and is not claimed here.

## Performance, graphics and controller settings

- The MIPS interpreter commits only GPRs written by an instruction rather than copying all 32 registers after every instruction; common RAM/BIOS/scratchpad instruction fetches and fixed-width reads use shorter paths. Normal progressive display frames are handed to the frontend through a reusable buffer pool. Interlaced output retains a safe field-history copy path.
- BIOS TTY output is checked only when execution reaches the relevant A0/B0 vectors, not after every instruction.
- On Windows, the dedicated emulation thread can request above-normal scheduler priority. The OS may schedule it on any available logical CPU; the MIPS instruction stream itself remains sequential and cannot safely be split across cores without a recompiler and hardware synchronization.
- Frame pacing supports a user-defined 1–1000 FPS cap or uncapped execution. The cap controls wall-clock pacing; it cannot make a frame finish faster than the core can execute it. Audio is synchronized at 60 FPS and muted at other rates because the current core emits a fixed 735 stereo samples per NTSC frame.
- The desktop output renderer can be selected between OpenGL (Glow) and Vulkan (wgpu). VSync is configurable. These renderers draw the desktop app/game image only; the PS1 GPU still uses the current CPU software renderer.
- Opaque rectangle fills and non-overlapping VRAM copies use contiguous row operations; overlapping copies keep the previous forward pixel order. 15-bit display output is converted from contiguous VRAM rows.
- Controller input reaches the emulation thread through one packed atomic snapshot rather than a mutex. The status bar reports last/average core time, estimated maximum core FPS, texture-upload time and dropped presentation frames.
- Controller Mapping includes editable keyboard and gamepad assignments for every PS1 button, code-drawn symbol icons, per-button clear/remap controls, automatic local persistence, preset save/load, and portable .psxctl import/export. Analog-stick deadzone and independent left/right Y-axis inversion remain available.

## Performance and stability updates

- The emulation worker uses monotonic 60 Hz frame pacing instead of blocking on the audio queue; audio chunks are delivered non-blockingly, and emulated hardware events are never skipped to improve reported FPS.
- The audio callback now preserves partially consumed frame chunks across device callbacks, preventing the tail of a 735-sample chunk from being discarded when the device requests smaller buffers.
- CD-ROM sector reads now detect end-of-image and invalid seek positions and return a drive error rather than indexing outside the image buffer.
- Memory-card sector access validates the requested sector before reading or writing fixed-size storage.
- Unknown CD-ROM command codes use the controller's invalid-command error response instead of an unimplemented panic.

- Audio samples are transferred in one frame-sized batch rather than hundreds of tiny channel messages per frame.
- The frame path moves the emulator's pixel buffer instead of allocating an extra RGBA copy.
- Low-power mode reduces display uploads to alternate frames and uses a smaller default window.
- Panics inside the emulator core are caught and reported in the status bar. Unsupported operations no longer automatically terminate the whole desktop app.
- Linked-list DMA tracks visited RAM headers and stops on a repeated address instead of freezing forever.
- Renderer VRAM coordinates wrap correctly at the 1024×512 boundaries; malformed quick fills are clamped safely.
- Zero-area textured/shaded triangles are ignored before interpolation can divide by zero.
- CD-ROM command 0Bh (Mute) is implemented; unsupported CD-ROM commands return a drive error rather than aborting.
- Unsupported SPU/GPU registers and unknown memory-mapped addresses use conservative fallbacks instead of panicking.

These guardrails improve stability and let some games progress further, but placeholder hardware behavior is not the same as full emulation. Compatibility still varies by title; PAL timing and several less-common GPU, CD-ROM, SPU and DMA behaviors remain incomplete.

## Emulator timing update

The frame runner now advances in blocks of up to 20 interpreter instructions, but shortens the block to stop at the next scheduled device deadline. All events that are already due are processed in deadline order before another CPU instruction runs. Repeating scheduler events retain their original cadence instead of being rescheduled relative to a late current clock, and equal-deadline events retain insertion order.

This reduces avoidable device-event lateness and scheduler drift. It is **not** a claim of cycle-accurate CPU timing: the current interpreter still uses a fixed two-cycle-per-instruction approximation, and the CPU, DMA, GPU, CD-ROM and SPU do not yet have independently modelled bus arbitration.

## Controls

Arrow keys = D-pad; K/L = Cross/Circle; I/J = Triangle/Square; Q/E = L1/R1; 1/3 = L2/R2; Backspace = Select; Enter = Start; F3 = Pause; F4 = Full Speed; Tab = toggle analog mode. USB gamepads are supported. Open **Settings → Controller Settings…** for stick deadzone and axis inversion.

## Build from source

Requires a current stable Rust toolchain and native platform build tools.

```powershell
cargo test
cargo build --release
```

The upstream core, renderer, CUE reader and proc-macro crate are included under `vendor/starpsx`, with the upstream GPL-3.0 license retained in [LICENSE-STARPSX](LICENSE-STARPSX).

## Credits and licensing

- **Sidd** — SIDD PSX project, branding and integration.
- **ChatGPT (OpenAI)** — development assistance.
- **Anjishnu Banerjee and StarPSX contributors** — original emulation core, software renderer, CUE reader and controller implementation.
- **StarPSX license:** GNU GPL version 3. See [LICENSE-STARPSX](LICENSE-STARPSX) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

This is an unofficial emulator and is not affiliated with Sony Interactive Entertainment. PlayStation is a trademark of Sony Interactive Entertainment.
