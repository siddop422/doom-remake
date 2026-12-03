# SIDD64 changelog

## 0.3.0

- Distinguish N64 cartridge rejection from 64DD disk rejection; stop blaming ordinary cartridge ROMs for missing 64DD IPL firmware.
- Preflight the expected Mupen64Plus system IPL location for .ndd images and expose a firmware-folder shortcut.
- Include the active core's latest warning/error text in failed game-load diagnostics.
- Add save-state slots 1–10 using Libretro serialization, with a SIDD64 state header and cartridge CRC guard.
- Parse the active core's legacy Libretro option descriptions and values, provide a UI and persist changes.
- Detect up to four SDL-compatible gamepads and assign them to controller ports in connection order.
- Add audio volume control, window-size presets, VSync application and performance telemetry.
- Add a basic in-game cheat-code submission/clear action.
- Add diagnostic-report clipboard copying.
- Treat audio and gamepad subsystem initialization as optional so headless or device-less Windows environments can still start the video frontend; surface unavailable devices in local logs.
- Add a `--self-test` command-line mode that extracts and initializes the embedded N64 core without creating a graphics window; use it for portable/installer CI checks on headless Windows hosts.
- Add a compressed per-user Windows installer and smoke-test the portable package, installer launch and uninstall.

Known limitations remain documented in README.md and CORE_PLAN.md. Rewind, custom controller profiles, full cheat management, debugger, frame advance, netplay and non-OpenGL host rendering are not included.
