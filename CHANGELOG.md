# Changelog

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
