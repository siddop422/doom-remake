# Changelog

## v0.2.0

- Batched SPU audio transfer into one queued chunk per emulated frame.
- Removed an extra frontend framebuffer copy.
- Added low-power half-rate display mode and a smaller default window.
- Added panic recovery and visible error reporting for emulator/core failures.
- Added loop detection for linked-list DMA to prevent hangs on cyclic chains.
- Fixed VRAM coordinate wrapping, negative quick-fill bounds, and zero-area triangle division.
- Implemented CD-ROM Mute (command 0Bh); unsupported CD-ROM commands now return an error response.
- Added safer fallbacks for unsupported SPU/GPU registers and unknown memory-mapped reads/writes.
- Added 2048-byte ISO image support alongside CUE/BIN/IMG/MDF and PS-EXE formats.

This release improves resilience and lowers frontend overhead; it does not make every PS1 title compatible or guarantee full speed on every CPU.
