# SIDD PSX

**A native Windows PlayStation emulator desktop application written in Rust. No browser, HTML, WebAssembly, Electron, WebView or .NET.**

SIDD PSX uses the open-source [StarPSX](https://github.com/kaezrr/starpsx) Rust emulation core by Anjishnu Banerjee and contributors. The desktop interface, project branding and integration are by **Sidd**, with development assistance from **ChatGPT**.

## Run

Download the standalone `SIDD-PSX.exe` from the **Build SIDD PSX (Windows)** GitHub Actions artifact. Double-click it. It opens its own native desktop window.

No browser or separate .NET/WebView runtime is required. The app uses a native eframe/egui desktop window, Rust emulation core, the Windows audio device and native file dialogs.

## First launch

1. Open **System → Load BIOS…** and select a legally dumped 512 KiB PlayStation BIOS (for example, SCPH-1001).
2. Choose **System → Load Game…** and open one of your own PS1 games.
3. For multi-track discs, select the `.cue` file with its BIN track files in the same folder. Single-file `.bin` and supported `.exe` / `.ps-exe` homebrew executables can also be loaded.
4. Configure controller behavior in **Settings** and open **Help → Controls** for the keyboard mapping.

The BIOS and commercial game files are not included.

## Features

- Rust MIPS R3000A CPU, GTE, GPU software renderer, DMA, timers, CD-ROM, MDEC and SPU.
- Real-time stereo game audio through the system output device.
- Native desktop window with 4:3 display scaling and nearest-neighbour image presentation.
- Keyboard and USB gamepad input, including analog controller mode.
- CUE/BIN disc images and supported PS-EXE executables.
- Persistent virtual memory card saved in the user's local application-data folder.
- Pause, restart, full-speed mode, VRAM display and native file pickers.
- Optimized release build with LTO, one codegen unit and stripped symbols.

## Controls

Arrow keys = D-pad; K/L = Cross/Circle; I/J = Triangle/Square; Q/E = L1/R1; 1/3 = L2/R2; Backspace = Select; Enter = Start; F3 = Pause; F4 = Full Speed; Tab = toggle analog mode. USB gamepads are supported.

## Compatibility

This is an actively developed emulator, not a promise that every PS1 game works. The upstream compatibility list marks Crash Bandicoot, Crash Bandicoot 2, Final Fantasy VII, Metal Gear Solid, Resident Evil 3, Ridge Racer and several other games as playable. Several other titles still have boot issues or glitches. See [Compatibility.md](Compatibility.md). The current upstream notes say PAL timing is not implemented, so NTSC games are the best starting point.

## Build from source

Requires a current stable Rust toolchain and native platform build tools.

```powershell
cargo build --release
```

## Credits and licensing

- **Sidd** — SIDD PSX project branding and integration.
- **ChatGPT (OpenAI)** — development assistance.
- **Anjishnu Banerjee and StarPSX contributors** — PlayStation emulation core, software renderer and controller implementation.
- **StarPSX license:** GNU GPL version 3. See [LICENSE-STARPSX](LICENSE-STARPSX).

This is an unofficial emulator and is not affiliated with Sony Interactive Entertainment. PlayStation is a trademark of Sony Interactive Entertainment.
