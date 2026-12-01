# SIDD PSX

**A native Windows PlayStation 1 emulator desktop application written in Rust. No browser, HTML, WebAssembly, Electron, WebView or .NET.**

SIDD PSX uses a locally maintained, patched copy of the open-source [StarPSX](https://github.com/kaezrr/starpsx) Rust emulation core by Anjishnu Banerjee and contributors. The desktop application, integration, branding and performance work are by **Sidd**, with development assistance from **ChatGPT**.

## Download

Open the [GitHub Releases page](https://github.com/siddop422/doom-remake/releases) and download `SIDD-PSX.exe` or the EXE-only ZIP for the latest version.

## First launch

1. Open **System → Load BIOS…** and select a legally dumped 512 KiB PlayStation BIOS.
2. Choose **System → Load Game…** and open one of your own PS1 games.
3. For multi-track discs, select the `.cue` file with its referenced track files in the same folder. Single-file raw `.bin` / `.img` / `.mdf` images and 2048-byte `.iso` images are supported. ISO sectors are wrapped into raw CD sectors before loading.
4. Use **Settings → Low-power display** on slower PCs. It skips alternate frontend display uploads; the emulation core still executes every frame.

The BIOS and commercial game files are not included.

## Display and performance controls

Open **Settings → Display & Performance…** to change the actual desktop window size (640×480 through 1366×768), preserve the game's output aspect ratio, enable integer pixel scaling, turn low-power frame presentation on/off, and show a live CPU-core frame-time/speed meter. Settings are saved in `%LOCALAPPDATA%\SIDD PSX\settings.ini`.

Normal presentation is now the default: low-power mode is OFF at first launch, so the frontend no longer silently displays only every other frame. The performance meter reports the measured time spent emulating one frame and its approximate percentage of the 60 Hz target. A value below 100% means the current core cannot keep up with real-time speed.

**Important:** these are desktop output-size/scaling controls. The emulator still uses the PS1's native framebuffer; true 2×/4× internal 3D upscaling needs a different GPU renderer and is not claimed here.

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

## Controls

Arrow keys = D-pad; K/L = Cross/Circle; I/J = Triangle/Square; Q/E = L1/R1; 1/3 = L2/R2; Backspace = Select; Enter = Start; F3 = Pause; F4 = Full Speed; Tab = toggle analog mode. USB gamepads are supported.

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
