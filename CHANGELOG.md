# Changelog

## 0.4.0

- Process every hardware event that is due before allowing another CPU instruction to run, including events sharing the same deadline.
- Advance the interpreter in bounded blocks that stop at the next scheduled device deadline instead of unconditional 40-cycle jumps.
- Anchor repeating scheduler events to their previous scheduled deadline to prevent cumulative drift when the system clock reaches them late.
- Preserve stable insertion order for events at the same cycle and add scheduler regression tests for deadline drift, ordering and zero-period repeats.
- Add portable mode using a `portable.flag` marker; settings, controller mappings, memory cards and diagnostic logs are kept in the adjacent `PortableData` folder.
- Rotate the startup diagnostic log at 1 MiB and retain one backup.
- Package the Windows release as a complete portable folder ZIP and a per-user Windows installer, while retaining the standalone EXE as an optional smaller download.
- Keep the current fixed two-cycle instruction approximation explicit; full cycle-accurate timing, DMA arbitration and a dynarec are not claimed in this release.

## 0.3.0

- Replace the old fixed turbo multiplier with a user-defined 1–1000 FPS emulation cap and a true uncapped mode; migrate existing v0.2.x settings automatically.
- Add deadline-based frame pacing with a short precision tail, overrun recovery and audio synchronization at the native 60 FPS rate.
- Remove the controller-state mutex from the emulation hot path and publish a compact atomic input snapshot instead.
- Add smoothed core frame-time, estimated maximum emulation FPS, frontend upload-time and dropped-presentation-frame telemetry.
- Optimize opaque software-GPU rectangle fills with contiguous row writes, and use bulk row copies for non-overlapping VRAM copies while preserving existing overlap/mask semantics.
- Convert 15-bit display framebuffers through contiguous row slices instead of repeated per-pixel coordinate reads.
- Remove an unnecessary Clone implementation from the owned frame-packet transport.
- Use full release LTO and keep the standalone Windows EXE under the existing 20 MiB gate.
- Document that the MIPS instruction stream remains sequential; no unsafe CPU parallelism or unverified dynarec is claimed.

## 0.2.5

- Fix startup failures caused by an unavailable or broken graphics backend: try the preferred OpenGL/WGPU presenter, then fall back to the other backend.
- Add a startup and panic log at `%LOCALAPPDATA%\\SIDD PSX\\startup.log` to make launch failures diagnosable.
- Add a Windows CI smoke test that launches the produced executable and verifies the process remains alive.

## 0.2.4

- Add configurable keyboard and gamepad assignments for all 16 PlayStation pad inputs.
- Add vector-drawn PS1 button icons, per-binding capture and clear controls, automatic mapping persistence, preset save/load, and portable `.psxctl` import/export.
- Recycle uploaded RGBA frame buffers through a resolution-aware renderer pool instead of cloning a full framebuffer at every VBlank.
- Reuse the frame pool for normal display output and the VRAM viewer. Interlaced output retains its safe field-history copy path.

## 0.2.3

- Reduce MIPS interpreter overhead with sparse GPR write-back, faster common instruction fetches, direct fixed-width memory reads and conditional BIOS TTY checks.
- Add an optional Windows above-normal scheduling priority for the dedicated emulation thread.
- Add 1×, 1.25×, 1.5×, 2×, 3× and unthrottled speed controls; turbo modes mute audio.
- Add selectable OpenGL (Glow) and Vulkan (wgpu) desktop output backends and a VSync preference.
- Add controller stick deadzone and independent left/right Y-axis inversion settings.
- Keep the existing 20 MiB executable size gate; Vulkan/OpenGL do not replace the current PS1 software GPU renderer.

## 0.2.2

- Add a dedicated Display & Performance settings window with working window-size selection from 640×480 to 1366×768.
- Add real aspect-preserving and integer-pixel scaling controls for the game framebuffer.
- Persist window/display preferences to the user's local SIDD PSX settings file.
- Turn off alternate-frame presentation by default so first launch does not intentionally reduce the visible update rate to approximately 30 FPS.
- Add a live core frame-time and estimated 60 Hz speed meter to expose interpreter performance instead of hiding slow frames.
- Keep the original PS1 framebuffer resolution; no fake internal 2×/4× upscaling settings are advertised.

## 0.2.1

- Pace NTSC frame execution with a monotonic clock, independent of audio-device availability.
- Make audio chunk submission non-blocking so a full output queue cannot stall the emulation worker.
- Preserve partially consumed audio chunks across CPAL callbacks so smaller device buffers do not discard samples.
- Return a CD-ROM drive error for out-of-range sector reads and guard CD header reads after invalid seeks.
- Prevent out-of-bounds memory-card sector reads and writes.
- Route unknown CD-ROM command codes through the normal invalid-command response.
- Add regression tests for disc EOF/seeking and malformed memory-card sector numbers.
- Update CI to check formatting, tests and Clippy, enforce a 20 MiB executable limit, and publish releases only from explicit version tags.

## 0.2.0

- Vendor the StarPSX core for local maintenance and patching.
- Batch audio transfer and remove an extra framebuffer copy.
- Add crash-containment and hardware bounds guardrails.
- Add ISO-sector wrapping and low-power display presentation.
