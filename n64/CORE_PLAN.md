# SIDD64 engineering plan — v0.3.0

## Current architecture

SIDD64 is a native Windows 10/11 x64 C++20 desktop frontend using Dear ImGui, SDL3 and OpenGL 3.3. Mupen64Plus-Next is hosted through the Libretro API and embedded in the application's Windows resource section. The executable extracts the core to a local cache; gameplay does not require network access or a separate core DLL download.

## v0.3.0 implementation

- Cartridge loading supports the normal z64/v64/n64 byte orders and header-validated aliases.
- 64DD .ndd loading checks for a user-supplied IPL at the Mupen64Plus system directory and gives disk-specific diagnostics.
- The Libretro log callback preserves core warnings/errors so failed launches can show a real core message instead of always blaming 64DD firmware.
- Save-state slots 1–10 use Libretro serialize/unserialize and include the cartridge CRC1/CRC2 in a small SIDD64 header.
- Legacy Libretro core options are parsed into descriptions and allowed values, rendered in the Tools page and persisted in settings.ini.
- SDL gamepads are hot-plug detected and assigned to up to four Libretro controller ports; Player 1 keyboard input remains the fallback.
- Settings persist audio gain, display-size presets and core options.
- Logs include local diagnostic output; the UI can open the log/data folder and copy a report.
- Windows packaging includes a standalone executable, a portable folder ZIP and an Inno Setup per-user installer.

## Host boundaries

- OpenGL 3.3 / GLideN64 is the only host hardware-render path currently wired. Vulkan/Direct3D host rendering is not implemented.
- Core option values are those reported by Mupen64Plus-Next's legacy Libretro option interface; SIDD64 does not invent unsupported settings.
- Gamepad assignment is automatic connection order. Custom mappings and saved profiles remain future work.
- The cheat interface currently submits one code to the first core cheat slot; it is not a full database or multi-slot editor.
- Save-state support depends on the active core exporting Libretro serialization and on the game remaining compatible with that saved state.
- Rewind, debugger panels, frame advance, trace capture, recording and netplay are future work.

## Testing and release criteria

The Windows workflow builds the embedded core host, runs the ROM parser tests and core-loader smoke test, packages the standalone executable and portable archive, compiles the installer, and smoke-tests installation/uninstallation. The workflow records the embedded core SHA-256 and package sizes. It does not claim every commercial game is compatible: title-by-title verification requires lawful test images and separate evidence.
