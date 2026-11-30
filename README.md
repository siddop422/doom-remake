# SIDD PSX

A compact PlayStation emulator frontend for Windows, Android and modern browsers. The emulator engine is eNGE, an open-source JavaScript PS1 emulator by Rene Kootstra (MIT). The frontend, branding, settings layout and packaging project are made by Sidd with the help of ChatGPT.

> Compatibility is not universal. eNGE is an actively developed emulator and individual games may have glitches or may not boot. Check the upstream compatibility notes before assuming a title works.

## Run in a browser

Open index.html in a modern browser with WebGL 2 support. For the installable offline PWA, publish this repository on a static HTTPS host and install it from the browser. The web app files are below the 2 MB source-size target; this excludes the browser itself, operating-system WebView runtime, BIOS files and game images.

## Load your files

- Choose a PlayStation BIOS image you legally dumped from your own console (commonly a 512 KiB BIOS file).
- Choose your own PS1 disc image: CUE/BIN, ISO, IMG, or a supported PS-EXE homebrew executable.
- For multi-track discs, select the CUE file together with its BIN tracks.
- No commercial game images or Sony BIOS are included.

This build does not promise support for every disc/container format. CHD/PBP support is not claimed.

## Features

- JavaScript PS1 emulation engine with WebGL 2 and optional experimental WebGPU rendering. WebGL 2 is the recommended compatibility backend.
- Keyboard, gamepad and mobile touch controls.
- Save states and two virtual memory cards.
- Q1/Q2/Q4 render quality, texture and sprite filtering, FMV/screen filters, TV effect and ambilight options.
- Output window sizing while keeping the original 4:3 display ratio.
- Local-file workflow; game and BIOS files are not uploaded by this frontend.
- PWA service-worker cache for the static app shell when hosted over HTTPS.

## Controls

Arrows = D-pad / left stick; D = Circle; X = Cross; S = Square; E = Triangle; R = R1; T = R2; W = L1; Q = L2; Enter = Start; Space = Select; I/J/K/L = right stick. Connected gamepads are also supported. Touch controls appear on mobile.

## Windows EXE

The desktop/ project builds a small Windows WebView2 launcher. Build it with .NET 8:

    dotnet publish desktop/PSXLauncher.csproj -c Release -r win-x64 --self-contained false -o publish/win

The target PC needs the .NET 8 Desktop Runtime and Microsoft Edge WebView2 Runtime. The published folder includes the EXE and the local web files it loads.

## Android APK

The android/ project is a lightweight Android WebView wrapper. GitHub Actions builds an installable debug APK on each push; download it from the workflow's Artifacts section.

## 2 MB target

The web app payload is below 2 MB. A compiled Windows application or Android APK also contains platform-specific wrapper/runtime pieces, so their final package size is not the same as the web payload.

## Credits and licenses

- Sidd — project direction, branding and frontend integration.
- ChatGPT (OpenAI) — development assistance.
- Rene Kootstra / eNGE — PlayStation emulation engine, MIT license. See LICENSE-ENGE.txt and the upstream project at https://github.com/kootstra-rene/enge-js.
- PlayStation is a trademark of Sony Interactive Entertainment. This project is unofficial and is not affiliated with or endorsed by Sony.

No copyrighted BIOS, game discs, or Sony assets are distributed.
