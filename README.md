# SIDD PSX

Compact PlayStation emulator frontend for browsers, Android and Windows. The emulation engine is eNGE by Rene Kootstra (MIT). The frontend and integration are made by Sidd with the help of ChatGPT.

## Windows — no separate runtime installer

Download the standalone `SiddPSX.exe` from the repository's GitHub Actions artifact. The EXE contains the entire web frontend and both graphics backends as an embedded resource, extracts the HTML into your local AppData folder, and opens it in the browser already installed on Windows. It does **not** require a separate .NET Desktop Runtime or WebView2 Runtime installation. Windows' installed browser is used for the WebGL/WebGPU graphics engine.

The native EXE itself is kept below 2 MB. The Windows build is a portable single EXE, not a setup program.

## Android

The `android/` project builds a debug APK through GitHub Actions. It uses Android's built-in WebView and has no separate .NET/WebView2 dependency.

## Web

Open `index.html` in a modern browser with WebGL 2 support, or host it on HTTPS to install it as a PWA.

## BIOS and game files

Bring your own PlayStation BIOS dumped from a console you own and your own game images. Supported input includes CUE/BIN, ISO, IMG and supported PS-EXE homebrew executables. Multi-track discs should be loaded with their CUE and BIN tracks. No BIOS or commercial game images are included. Compatibility is not universal; consult the upstream eNGE compatibility notes.

## Features

- PS1 CPU, GPU, GTE, CD-ROM and sound emulation provided by eNGE.
- WebGL 2 backend and optional experimental WebGPU backend.
- Q1/Q2/Q4 quality, texture/sprite/FMVs filters and TV effect.
- Keyboard, gamepad and mobile virtual controls.
- Save states and two memory cards.
- Window/display size settings and 4:3 output.

## Controls

Arrow keys = D-pad / left stick; D = Circle; X = Cross; S = Square; E = Triangle; R = R1; T = R2; W = L1; Q = L2; Enter = Start; Space = Select; I/J/K/L = right stick. Gamepads and mobile touch controls are supported.

## Credits and licensing

- Sidd — project direction, branding and frontend integration.
- ChatGPT (OpenAI) — development assistance.
- Rene Kootstra / eNGE — PS1 emulation engine, MIT license; see `LICENSE-ENGE.txt` and https://github.com/kootstra-rene/enge-js.
- PlayStation is a trademark of Sony Interactive Entertainment. This is an unofficial project and is not affiliated with Sony.

No copyrighted BIOS, discs or Sony assets are distributed.
