#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

use std::path::{Path, PathBuf};
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::sync::atomic::{AtomicBool, AtomicU32, AtomicU64, Ordering};
use std::sync::Arc;
use std::thread;
use std::time::{Duration, Instant};

use anyhow::{Context, Result, anyhow};
use cpal::traits::{DeviceTrait, HostTrait, StreamTrait};
use crossbeam::channel::{self, Receiver, Sender};
use eframe::egui::{self, Color32, TextureHandle, TextureOptions};
use gilrs::{Axis as PadAxis, Button as PadButton, EventType, Gilrs};
use starpsx_core::{Media, PSXBuilder, System};

const BIOS_SIZE: usize = 0x80000;
const CARD_SIZE: usize = 0x20000;
const AUDIO_RATE: u32 = 44_100;
const RAW_SECTOR_SIZE: usize = 2_352;
const ISO_SECTOR_SIZE: usize = 2_048;
const WINDOW_SIZES: [(u32, u32); 6] = [
    (640, 480),
    (800, 600),
    (960, 720),
    (1024, 768),
    (1280, 720),
    (1366, 768),
];

#[derive(Clone, Copy, PartialEq)]
struct UiPreferences {
    window_width: u32,
    window_height: u32,
    keep_aspect: bool,
    integer_scale: bool,
    low_power_display: bool,
    show_performance: bool,
    use_vulkan: bool,
    vsync: bool,
    prioritize_emulation: bool,
    frame_cap_fps: u32,
    controller_deadzone: u8,
    invert_left_y: bool,
    invert_right_y: bool,
}

impl Default for UiPreferences {
    fn default() -> Self {
        Self {
            window_width: 800,
            window_height: 600,
            keep_aspect: true,
            integer_scale: false,
            // Do not silently halve presentation to 30 FPS on first launch.
            low_power_display: false,
            show_performance: true,
            use_vulkan: false,
            vsync: true,
            prioritize_emulation: true,
            frame_cap_fps: 60,
            controller_deadzone: 55,
            invert_left_y: false,
            invert_right_y: false,
        }
    }
}


#[cfg(windows)]
fn set_emulation_thread_priority(enabled: bool) {
    if !enabled {
        return;
    }

    use std::ffi::c_void;

    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GetCurrentThread() -> *mut c_void;
        fn SetThreadPriority(thread: *mut c_void, priority: i32) -> i32;
    }

    // SAFETY: GetCurrentThread returns this thread's pseudo-handle, accepted by SetThreadPriority.
    unsafe {
        let _ = SetThreadPriority(GetCurrentThread(), 1); // THREAD_PRIORITY_ABOVE_NORMAL
    }
}

#[cfg(not(windows))]
fn set_emulation_thread_priority(_enabled: bool) {}

fn portable_data_dir(executable: &Path) -> Option<PathBuf> {
    let application_dir = executable.parent()?;
    application_dir
        .join("portable.flag")
        .is_file()
        .then(|| application_dir.join("PortableData"))
}

fn app_data_dir() -> PathBuf {
    if let Ok(executable) = std::env::current_exe()
        && let Some(portable_dir) = portable_data_dir(&executable)
    {
        return portable_dir;
    }

    dirs::data_local_dir()
        .unwrap_or_else(std::env::temp_dir)
        .join("SIDD PSX")
}

fn load_ui_preferences(path: &Path) -> UiPreferences {
    let mut prefs = UiPreferences::default();
    let Ok(contents) = std::fs::read_to_string(path) else {
        return prefs;
    };

    for line in contents.lines() {
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        match key.trim() {
            "window_width" => {
                if let Ok(width) = value.trim().parse::<u32>() {
                    prefs.window_width = width.clamp(640, 1366);
                }
            }
            "window_height" => {
                if let Ok(height) = value.trim().parse::<u32>() {
                    prefs.window_height = height.clamp(480, 768);
                }
            }
            "keep_aspect" => prefs.keep_aspect = value.trim() != "false",
            "integer_scale" => prefs.integer_scale = value.trim() == "true",
            "low_power_display" => prefs.low_power_display = value.trim() == "true",
            "show_performance" => prefs.show_performance = value.trim() != "false",
            "graphics_backend" => prefs.use_vulkan = value.trim().eq_ignore_ascii_case("vulkan"),
            "vsync" => prefs.vsync = value.trim() != "false",
            "prioritize_emulation" => prefs.prioritize_emulation = value.trim() != "false",
            "frame_cap_fps" => {
                if let Ok(fps) = value.trim().parse::<u32>() {
                    prefs.frame_cap_fps = fps.min(1000);
                }
            }
            // Migrate existing v0.2.x speed multipliers into their equivalent
            // frame-rate caps without changing old saved user settings.
            "turbo_percent" => {
                if let Ok(speed) = value.trim().parse::<u32>() {
                    prefs.frame_cap_fps = match speed {
                        0 => 0, 100 => 60, 125 => 75, 150 => 90,
                        200 => 120, 300 => 180, _ => prefs.frame_cap_fps,
                    };
                }
            }
            "controller_deadzone" => {
                if let Ok(deadzone) = value.trim().parse::<u8>() {
                    prefs.controller_deadzone = deadzone.clamp(5, 95);
                }
            }
            "invert_left_y" => prefs.invert_left_y = value.trim() == "true",
            "invert_right_y" => prefs.invert_right_y = value.trim() == "true",
            _ => {}
        }
    }

    prefs
}

fn save_ui_preferences(path: &Path, prefs: UiPreferences) {
    let contents = format!(
        "window_width={}\nwindow_height={}\nkeep_aspect={}\ninteger_scale={}\nlow_power_display={}\nshow_performance={}\ngraphics_backend={}\nvsync={}\nprioritize_emulation={}\nframe_cap_fps={}\ncontroller_deadzone={}\ninvert_left_y={}\ninvert_right_y={}\n",
        prefs.window_width,
        prefs.window_height,
        prefs.keep_aspect,
        prefs.integer_scale,
        prefs.low_power_display,
        prefs.show_performance,
        if prefs.use_vulkan { "vulkan" } else { "opengl" },
        prefs.vsync,
        prefs.prioritize_emulation,
        prefs.frame_cap_fps,
        prefs.controller_deadzone,
        prefs.invert_left_y,
        prefs.invert_right_y
    );
    if let Some(parent) = path.parent() {
        let _ = std::fs::create_dir_all(parent);
    }
    let _ = std::fs::write(path, contents);
}

struct FramePacket {
    buffer: starpsx_renderer::FrameBuffer,
}

#[derive(Clone, Copy, Debug, PartialEq)]
struct PadState {
    buttons: u16,
    analog: bool,
    left: (u8, u8),
    right: (u8, u8),
}

impl Default for PadState {
    fn default() -> Self {
        Self {
            buttons: 0xFFFF,
            analog: false,
            left: (0x80, 0x80),
            right: (0x80, 0x80),
        }
    }
}

#[inline]
fn encode_pad_state(state: PadState) -> u64 {
    u64::from(state.buttons)
        | ((state.analog as u64) << 16)
        | (u64::from(state.left.0) << 17)
        | (u64::from(state.left.1) << 25)
        | (u64::from(state.right.0) << 33)
        | (u64::from(state.right.1) << 41)
}

#[inline]
fn decode_pad_state(bits: u64) -> PadState {
    PadState {
        buttons: bits as u16,
        analog: (bits >> 16) & 1 != 0,
        left: ((bits >> 17) as u8, (bits >> 25) as u8),
        right: ((bits >> 33) as u8, (bits >> 41) as u8),
    }
}

enum WorkerCommand {
    Start(System),
    RecycleFrame(starpsx_renderer::FrameBuffer),
    Stop,
    Shutdown,
}

struct Worker {
    command_tx: Sender<WorkerCommand>,
    frame_rx: Receiver<FramePacket>,
    status_rx: Receiver<String>,
    pad: Arc<AtomicU64>,
    paused: Arc<AtomicBool>,
    frame_cap_fps: Arc<AtomicU32>,
    show_vram: Arc<AtomicBool>,
    low_power: Arc<AtomicBool>,
    frame_work_us: Arc<AtomicU64>,
    frame_average_us: Arc<AtomicU64>,
    dropped_frames: Arc<AtomicU64>,
    frame_upload_us: Arc<AtomicU64>,
}

impl Worker {
    fn new(
        card_path: PathBuf,
        audio_tx: Option<Sender<Vec<[i16; 2]>>>,
        low_power_default: bool,
        frame_cap_fps_default: u32,
        prioritize_emulation: bool,
    ) -> Self {
        let (command_tx, command_rx) = channel::unbounded();
        let (frame_tx, frame_rx) = channel::bounded(1);
        let (status_tx, status_rx) = channel::bounded(4);
        let pad = Arc::new(AtomicU64::new(encode_pad_state(PadState::default())));
        let paused = Arc::new(AtomicBool::new(true));
        let frame_cap_fps = Arc::new(AtomicU32::new(frame_cap_fps_default.min(1000)));
        let show_vram = Arc::new(AtomicBool::new(false));
        let low_power = Arc::new(AtomicBool::new(low_power_default));
        let frame_work_us = Arc::new(AtomicU64::new(0));
        let frame_average_us = Arc::new(AtomicU64::new(0));
        let dropped_frames = Arc::new(AtomicU64::new(0));
        let frame_upload_us = Arc::new(AtomicU64::new(0));

        let worker_pad = Arc::clone(&pad);
        let worker_paused = Arc::clone(&paused);
        let worker_frame_cap_fps = Arc::clone(&frame_cap_fps);
        let worker_show_vram = Arc::clone(&show_vram);
        let worker_low_power = Arc::clone(&low_power);
        let worker_frame_work_us = Arc::clone(&frame_work_us);
        let worker_frame_average_us = Arc::clone(&frame_average_us);
        let worker_dropped_frames = Arc::clone(&dropped_frames);

        thread::Builder::new()
            .name("sidd-psx-emulation".into())
            .spawn(move || {
                emulation_thread(
                    command_rx,
                    frame_tx,
                    worker_pad,
                    worker_paused,
                    worker_frame_cap_fps,
                    worker_show_vram,
                    worker_low_power,
                    worker_frame_work_us,
                    worker_frame_average_us,
                    worker_dropped_frames,
                    prioritize_emulation,
                    status_tx,
                    audio_tx,
                    card_path,
                );
            })
            .expect("Could not start the PS1 emulation thread");

        Self {
            command_tx,
            frame_rx,
            status_rx,
            pad,
            paused,
            frame_cap_fps,
            show_vram,
            low_power,
            frame_work_us,
            frame_average_us,
            dropped_frames,
            frame_upload_us,
        }
    }

    fn start(&self, system: System) {
        let _ = self.command_tx.send(WorkerCommand::Start(system));
        self.paused.store(false, Ordering::Relaxed);
    }

    fn stop(&self) {
        let _ = self.command_tx.send(WorkerCommand::Stop);
        self.paused.store(true, Ordering::Relaxed);
    }
}

impl Drop for Worker {
    fn drop(&mut self) {
        let _ = self.command_tx.send(WorkerCommand::Shutdown);
    }
}

fn panic_reason(payload: &(dyn std::any::Any + Send)) -> String {
    if let Some(message) = payload.downcast_ref::<&str>() {
        (*message).to_string()
    } else if let Some(message) = payload.downcast_ref::<String>() {
        message.clone()
    } else {
        "unknown emulator core panic".to_string()
    }
}

fn emulation_thread(
    command_rx: Receiver<WorkerCommand>,
    frame_tx: Sender<FramePacket>,
    pad: Arc<AtomicU64>,
    paused: Arc<AtomicBool>,
    frame_cap_fps: Arc<AtomicU32>,
    show_vram: Arc<AtomicBool>,
    low_power: Arc<AtomicBool>,
    frame_work_us: Arc<AtomicU64>,
    frame_average_us: Arc<AtomicU64>,
    dropped_frames: Arc<AtomicU64>,
    prioritize_emulation: bool,
    status_tx: Sender<String>,
    audio_tx: Option<Sender<Vec<[i16; 2]>>>,
    card_path: PathBuf,
) {
    set_emulation_thread_priority(prioritize_emulation);
    let mut system: Option<System> = None;
    let mut skip_next_display = false;
    let mut next_frame_deadline = Instant::now();

    loop {
        while let Ok(command) = command_rx.try_recv() {
            match command {
                WorkerCommand::Start(new_system) => {
                    system = Some(new_system);
                    paused.store(false, Ordering::Relaxed);
                }
                WorkerCommand::RecycleFrame(frame) => {
                    if let Some(emu) = system.as_mut() {
                        emu.recycle_frame_buffer(frame);
                    }
                }
                WorkerCommand::Stop => {
                    system = None;
                    paused.store(true, Ordering::Relaxed);
                }
                WorkerCommand::Shutdown => return,
            }
        }

        if paused.load(Ordering::Relaxed) {
            next_frame_deadline = Instant::now();
            thread::sleep(Duration::from_millis(10));
            continue;
        }

        let Some(emu) = system.as_mut() else {
            thread::sleep(Duration::from_millis(20));
            continue;
        };

        let input = decode_pad_state(pad.load(Ordering::Relaxed));
        let gamepad = emu.gamepad_mut();
        gamepad.set_buttons(input.buttons);
        gamepad.set_analog_mode(input.analog);
        gamepad.set_stick_axis(input.left, input.right);

        // Measure actual core execution time (excluding frontend sleep). This
        // exposes whether the interpreter can sustain the PS1's target rate.
        let frame_started = Instant::now();
        let frame_result = catch_unwind(AssertUnwindSafe(|| {
            emu.run_frame(show_vram.load(Ordering::Relaxed));
        }));
        let work_micros = frame_started.elapsed().as_micros().min(u128::from(u64::MAX)) as u64;
        frame_work_us.store(work_micros, Ordering::Relaxed);
        let previous_average = frame_average_us.load(Ordering::Relaxed);
        let average = if previous_average == 0 {
            work_micros
        } else {
            (previous_average.saturating_mul(7) + work_micros) / 8
        };
        frame_average_us.store(average, Ordering::Relaxed);

        // Catch core panics (unsupported operations, malformed DMA, bad disc
        // data) so one game cannot terminate the entire desktop application.
        if let Err(payload) = frame_result {
            let reason = panic_reason(payload.as_ref());
            let _ = status_tx.try_send(format!("Emulation stopped safely: {reason}"));
            system = None;
            paused.store(true, Ordering::Relaxed);
            continue;
        }

        let frame_cap = frame_cap_fps.load(Ordering::Relaxed).min(1000);
        if frame_cap == 60 {
            if let Some(audio) = &audio_tx {
                // 735 samples at 44.1 kHz are exactly one 60 Hz NTSC frame.
                let _ = audio.try_send(emu.audio_samples.clone());
            }
        }

        // Zero removes all wall-clock pacing; other values are a user-selected
        // emulator frame-rate cap, not a promise that the core can reach it.
        if frame_cap == 0 {
            next_frame_deadline = Instant::now();
        } else {
            let interval_ns = 1_000_000_000u64 / u64::from(frame_cap);
            let frame_interval = Duration::from_nanos(interval_ns.max(1));
            next_frame_deadline += frame_interval;
            let now = Instant::now();
            if next_frame_deadline > now {
                let remaining = next_frame_deadline - now;
                let spin_window = Duration::from_nanos((interval_ns / 8).min(500_000));
                if remaining > spin_window {
                    thread::sleep(remaining - spin_window);
                }
                while Instant::now() < next_frame_deadline {
                    std::hint::spin_loop();
                }
            } else if now.saturating_duration_since(next_frame_deadline)
                > frame_interval.saturating_mul(2)
            {
                next_frame_deadline = now;
            }
        }

        if let Some(frame) = emu.frame_buffer.take() {
            if !low_power.load(Ordering::Relaxed) || !skip_next_display {
                let packet = FramePacket { buffer: frame };
                match frame_tx.try_send(packet) {
                    Ok(()) => {}
                    Err(crossbeam::channel::TrySendError::Full(packet)) => {
                        dropped_frames.fetch_add(1, Ordering::Relaxed);
                        emu.recycle_frame_buffer(packet.buffer);
                    }
                    Err(crossbeam::channel::TrySendError::Disconnected(packet)) => {
                        emu.recycle_frame_buffer(packet.buffer);
                    }
                }
            } else {
                emu.recycle_frame_buffer(frame);
            }
            skip_next_display = !skip_next_display;

            if let Some(card) = emu.memory_card()
                && let Some(data) = card.dirty_data()
            {
                let temp_path = card_path.with_extension("mcd.tmp");
                if let Err(error) = std::fs::write(&temp_path, data)
                    .and_then(|()| std::fs::rename(&temp_path, &card_path))
                {
                    let _ = status_tx.try_send(format!("Memory-card save failed: {error}"));
                }
            }
        }
    }
}

struct AudioChunkReader {
    receiver: Receiver<Vec<[i16; 2]>>,
    current_chunk: Option<Vec<[i16; 2]>>,
    cursor: usize,
}

impl AudioChunkReader {
    fn new(receiver: Receiver<Vec<[i16; 2]>>) -> Self {
        Self {
            receiver,
            current_chunk: None,
            cursor: 0,
        }
    }

    fn fill(&mut self, output: &mut [i16]) {
        for frame in output.chunks_exact_mut(2) {
            if self.cursor >= self.current_chunk.as_ref().map_or(0, Vec::len) {
                self.current_chunk = self.receiver.try_recv().ok();
                self.cursor = 0;
            }

            let sample = match self.current_chunk.as_ref() {
                Some(samples) if self.cursor < samples.len() => {
                    let sample = samples[self.cursor];
                    self.cursor += 1;
                    sample
                }
                _ => [0, 0],
            };
            frame[0] = sample[0];
            frame[1] = sample[1];
        }
    }
}

fn create_audio_output() -> Option<(cpal::Stream, Sender<Vec<[i16; 2]>>)> {
    let device = cpal::default_host().default_output_device()?;
    let config = cpal::StreamConfig {
        channels: 2,
        sample_rate: AUDIO_RATE,
        buffer_size: cpal::BufferSize::Default,
    };
    let (sender, receiver) = channel::bounded::<Vec<[i16; 2]>>(4);
    // Keep partially consumed frame chunks between device callbacks. A
    // callback commonly requests fewer than 735 samples, so its cursor must
    // survive after the closure invocation returns.
    let mut audio_reader = AudioChunkReader::new(receiver);
    let stream = device
        .build_output_stream(
            &config,
            move |output: &mut [i16], _| audio_reader.fill(output),
            |error| eprintln!("Audio output error: {error}"),
            None,
        )
        .ok()?;

    stream.play().ok()?;
    Some((stream, sender))
}

fn load_bios(path: &Path) -> Result<Box<[u8; BIOS_SIZE]>> {
    let data = std::fs::read(path).with_context(|| format!("Could not read BIOS: {}", path.display()))?;
    let bios: [u8; BIOS_SIZE] = data
        .try_into()
        .map_err(|_| anyhow!("A PlayStation BIOS must be exactly 512 KiB"))?;
    Ok(Box::new(bios))
}

fn load_memory_card(path: &Path) -> Result<Box<[u8; CARD_SIZE]>> {
    let data = match std::fs::read(path) {
        Ok(data) => data,
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => {
            let mut blank = vec![0u8; CARD_SIZE];
            blank[0] = b'M';
            blank[1] = b'C';
            if let Some(parent) = path.parent() {
                std::fs::create_dir_all(parent)?;
            }
            std::fs::write(path, &blank)?;
            blank
        }
        Err(error) => return Err(error.into()),
    };

    let card: [u8; CARD_SIZE] = data
        .try_into()
        .map_err(|_| anyhow!("Memory card file must be exactly 128 KiB"))?;
    Ok(Box::new(card))
}

fn bcd(value: usize) -> u8 {
    (((value / 10) as u8) << 4) | (value % 10) as u8
}

// The core reads raw 2352-byte CD sectors. Convert common 2048-byte ISO
// sectors into minimal Mode-2/Form-1 sectors for single-track data images.
fn load_disc_bytes(path: &Path) -> Result<Vec<u8>> {
    let bytes = std::fs::read(path)
        .with_context(|| format!("Could not read disc image: {}", path.display()))?;
    if bytes.is_empty() {
        return Err(anyhow!("Disc image is empty"));
    }
    if bytes.len().is_multiple_of(RAW_SECTOR_SIZE) {
        return Ok(bytes);
    }
    if !bytes.len().is_multiple_of(ISO_SECTOR_SIZE) {
        return Err(anyhow!(
            "Disc image size is not aligned to raw 2352-byte or ISO 2048-byte sectors. For multi-track games, load the CUE file."
        ));
    }

    let sectors = bytes.len() / ISO_SECTOR_SIZE;
    let mut raw = vec![0u8; sectors * RAW_SECTOR_SIZE];
    for (lba, (source, target)) in bytes
        .chunks_exact(ISO_SECTOR_SIZE)
        .zip(raw.chunks_exact_mut(RAW_SECTOR_SIZE))
        .enumerate()
    {
        target[1..11].fill(0xFF);
        let absolute = lba + 150;
        target[12] = bcd(absolute / (60 * 75));
        target[13] = bcd((absolute / 75) % 60);
        target[14] = bcd(absolute % 75);
        target[15] = 2;
        target[16..24].fill(0);
        target[24..24 + ISO_SECTOR_SIZE].copy_from_slice(source);
        // The core consumes the data/subheader bytes but does not verify EDC/ECC.
    }
    Ok(raw)
}

fn build_system(
    bios: &[u8; BIOS_SIZE],
    game: Option<&Path>,
    card_path: &Path,
) -> Result<System> {
    let mut builder = PSXBuilder::new(Box::new(*bios));

    if let Some(path) = game {
        let media = match path.extension().and_then(|ext| ext.to_str()).unwrap_or("").to_ascii_lowercase().as_str() {
            "cue" => Media::Disc(cue::build_disk(path)?),
            "bin" | "img" | "iso" | "mdf" => Media::Binary(load_disc_bytes(path)?),
            "exe" | "ps-exe" => Media::Executable(std::fs::read(path)?),
            _ => return Err(anyhow!("Unsupported file. Choose CUE, BIN, IMG, ISO, MDF, EXE or PS-EXE.")),
        };
        builder = builder.with_media(media);
    }

    Ok(builder.with_card(load_memory_card(card_path)?).build()?)
}

fn apply_stick_deadzone(value: f32, deadzone: f32) -> f32 {
    let magnitude = value.abs();
    if magnitude <= deadzone {
        0.0
    } else {
        value.signum() * ((magnitude - deadzone) / (1.0 - deadzone)).min(1.0)
    }
}

fn axis_byte(value: f32, invert: bool) -> u8 {
    let value = if invert { -value } else { value };
    ((value.clamp(-1.0, 1.0) + 1.0) * 127.5).round() as u8
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum BindingKind { Keyboard, Gamepad }

#[derive(Clone, Copy, Debug, PartialEq)]
struct ControllerMapping {
    keyboard: [Option<egui::Key>; 16],
    gamepad: [Option<PadButton>; 16],
}

impl Default for ControllerMapping {
    fn default() -> Self {
        Self {
            keyboard: [
                Some(egui::Key::Backspace), Some(egui::Key::Num2),
                Some(egui::Key::Num4), Some(egui::Key::Enter),
                Some(egui::Key::ArrowUp), Some(egui::Key::ArrowRight),
                Some(egui::Key::ArrowDown), Some(egui::Key::ArrowLeft),
                Some(egui::Key::Num1), Some(egui::Key::Num3),
                Some(egui::Key::Q), Some(egui::Key::E),
                Some(egui::Key::I), Some(egui::Key::L),
                Some(egui::Key::K), Some(egui::Key::J),
            ],
            gamepad: [
                Some(PadButton::Select), Some(PadButton::LeftThumb),
                Some(PadButton::RightThumb), Some(PadButton::Start),
                Some(PadButton::DPadUp), Some(PadButton::DPadRight),
                Some(PadButton::DPadDown), Some(PadButton::DPadLeft),
                Some(PadButton::LeftTrigger2), Some(PadButton::RightTrigger2),
                Some(PadButton::LeftTrigger), Some(PadButton::RightTrigger),
                Some(PadButton::North), Some(PadButton::East),
                Some(PadButton::South), Some(PadButton::West),
            ],
        }
    }
}

fn egui_key_from_name(name: &str) -> Option<egui::Key> {
    Some(match name {
        "A" => egui::Key::A, "B" => egui::Key::B, "C" => egui::Key::C,
        "D" => egui::Key::D, "E" => egui::Key::E, "F" => egui::Key::F,
        "G" => egui::Key::G, "H" => egui::Key::H, "I" => egui::Key::I,
        "J" => egui::Key::J, "K" => egui::Key::K, "L" => egui::Key::L,
        "M" => egui::Key::M, "N" => egui::Key::N, "O" => egui::Key::O,
        "P" => egui::Key::P, "Q" => egui::Key::Q, "R" => egui::Key::R,
        "S" => egui::Key::S, "T" => egui::Key::T, "U" => egui::Key::U,
        "V" => egui::Key::V, "W" => egui::Key::W, "X" => egui::Key::X,
        "Y" => egui::Key::Y, "Z" => egui::Key::Z,
        "Num0" => egui::Key::Num0, "Num1" => egui::Key::Num1,
        "Num2" => egui::Key::Num2, "Num3" => egui::Key::Num3,
        "Num4" => egui::Key::Num4, "Num5" => egui::Key::Num5,
        "Num6" => egui::Key::Num6, "Num7" => egui::Key::Num7,
        "Num8" => egui::Key::Num8, "Num9" => egui::Key::Num9,
        "F1" => egui::Key::F1, "F2" => egui::Key::F2, "F3" => egui::Key::F3,
        "F4" => egui::Key::F4, "F5" => egui::Key::F5, "F6" => egui::Key::F6,
        "F7" => egui::Key::F7, "F8" => egui::Key::F8, "F9" => egui::Key::F9,
        "F10" => egui::Key::F10, "F11" => egui::Key::F11, "F12" => egui::Key::F12,
        "F13" => egui::Key::F13, "F14" => egui::Key::F14, "F15" => egui::Key::F15,
        "F16" => egui::Key::F16, "F17" => egui::Key::F17, "F18" => egui::Key::F18,
        "F19" => egui::Key::F19, "F20" => egui::Key::F20, "F21" => egui::Key::F21,
        "F22" => egui::Key::F22, "F23" => egui::Key::F23, "F24" => egui::Key::F24,
        "F25" => egui::Key::F25, "F26" => egui::Key::F26, "F27" => egui::Key::F27,
        "F28" => egui::Key::F28, "F29" => egui::Key::F29, "F30" => egui::Key::F30,
        "F31" => egui::Key::F31, "F32" => egui::Key::F32, "F33" => egui::Key::F33,
        "F34" => egui::Key::F34, "F35" => egui::Key::F35,
        "ArrowUp" => egui::Key::ArrowUp, "ArrowDown" => egui::Key::ArrowDown,
        "ArrowLeft" => egui::Key::ArrowLeft, "ArrowRight" => egui::Key::ArrowRight,
        "Enter" => egui::Key::Enter, "Escape" => egui::Key::Escape,
        "Space" => egui::Key::Space, "Tab" => egui::Key::Tab,
        "Backspace" => egui::Key::Backspace, "Delete" => egui::Key::Delete,
        "Insert" => egui::Key::Insert, "Home" => egui::Key::Home,
        "End" => egui::Key::End, "PageUp" => egui::Key::PageUp,
        "PageDown" => egui::Key::PageDown, "Plus" => egui::Key::Plus,
        "Equals" => egui::Key::Equals, "Minus" => egui::Key::Minus,
        "Period" => egui::Key::Period, "Comma" => egui::Key::Comma,
        "Slash" => egui::Key::Slash, "Backslash" => egui::Key::Backslash,
        "Colon" => egui::Key::Colon, "Semicolon" => egui::Key::Semicolon,
        "Quote" => egui::Key::Quote, "OpenBracket" => egui::Key::OpenBracket,
        "CloseBracket" => egui::Key::CloseBracket, "OpenCurlyBracket" => egui::Key::OpenCurlyBracket,
        "CloseCurlyBracket" => egui::Key::CloseCurlyBracket, "Backtick" => egui::Key::Backtick,
        "Pipe" => egui::Key::Pipe, "Questionmark" => egui::Key::Questionmark,
        "Exclamationmark" => egui::Key::Exclamationmark,
        "Copy" => egui::Key::Copy, "Cut" => egui::Key::Cut, "Paste" => egui::Key::Paste,
        "BrowserBack" => egui::Key::BrowserBack,
        _ => return None,
    })
}
fn pad_button_from_name(name: &str) -> Option<PadButton> {
    Some(match name {
        "South" => PadButton::South, "East" => PadButton::East,
        "North" => PadButton::North, "West" => PadButton::West,
        "C" => PadButton::C, "Z" => PadButton::Z,
        "LeftTrigger" => PadButton::LeftTrigger, "LeftTrigger2" => PadButton::LeftTrigger2,
        "RightTrigger" => PadButton::RightTrigger, "RightTrigger2" => PadButton::RightTrigger2,
        "Select" => PadButton::Select, "Start" => PadButton::Start,
        "Mode" => PadButton::Mode,
        "Unknown" => PadButton::Unknown,
        "LeftThumb" => PadButton::LeftThumb, "RightThumb" => PadButton::RightThumb,
        "DPadUp" => PadButton::DPadUp, "DPadDown" => PadButton::DPadDown,
        "DPadLeft" => PadButton::DPadLeft, "DPadRight" => PadButton::DPadRight,
        _ => return None,
    })
}

fn serialize_controller_mapping(mapping: ControllerMapping) -> String {
    let mut output = String::from("SIDD-PSX-CONTROLLER|1\n");
    for index in 0..16 {
        let key = mapping.keyboard[index].map(|value| format!("{value:?}")).unwrap_or_else(|| "-".into());
        let button = mapping.gamepad[index].map(|value| format!("{value:?}")).unwrap_or_else(|| "-".into());
        output.push_str(&format!("keyboard.{index}={key}\ngamepad.{index}={button}\n"));
    }
    output
}

fn parse_controller_mapping(text: &str) -> Result<ControllerMapping> {
    anyhow::ensure!(text.lines().next() == Some("SIDD-PSX-CONTROLLER|1"), "Unsupported controller preset format");
    let mut mapping = ControllerMapping { keyboard: [None; 16], gamepad: [None; 16] };
    for line in text.lines().skip(1) {
        let Some((key, value)) = line.split_once("=") else { continue; };
        let Some((kind, index_text)) = key.split_once(".") else { continue; };
        let Ok(index) = index_text.parse::<usize>() else { continue; };
        if index >= 16 { continue; }
        match kind {
            "keyboard" => mapping.keyboard[index] = if value == "-" { None } else { Some(egui_key_from_name(value).ok_or_else(|| anyhow!("Unknown keyboard key: {value}"))?) },
            "gamepad" => mapping.gamepad[index] = if value == "-" { None } else { Some(pad_button_from_name(value).ok_or_else(|| anyhow!("Unknown gamepad button: {value}"))?) },
            _ => {}
        }
    }
    Ok(mapping)
}

fn load_controller_mapping(path: &Path) -> ControllerMapping {
    std::fs::read_to_string(path).ok().and_then(|text| parse_controller_mapping(&text).ok()).unwrap_or_default()
}

fn write_controller_mapping(path: &Path, mapping: ControllerMapping) -> Result<()> {
    if let Some(parent) = path.parent() { std::fs::create_dir_all(parent)?; }
    std::fs::write(path, serialize_controller_mapping(mapping))?;
    Ok(())
}

const PSX_BUTTON_NAMES: [&str; 16] = [
    "Select", "L3", "R3", "Start", "Up", "Right", "Down", "Left",
    "L2", "R2", "L1", "R1", "Triangle", "Circle", "Cross", "Square",
];

fn paint_psx_button_icon(ui: &mut egui::Ui, index: usize) {
    let (rect, _) = ui.allocate_exact_size(egui::vec2(32.0, 32.0), egui::Sense::hover());
    let painter = ui.painter_at(rect);
    let color = match index {
        0..=3 => Color32::from_rgb(62, 78, 104),
        4..=7 => Color32::from_rgb(63, 95, 116),
        8..=11 => Color32::from_rgb(116, 82, 55),
        12 => Color32::from_rgb(55, 145, 95),
        13 => Color32::from_rgb(174, 73, 94),
        14 => Color32::from_rgb(70, 128, 202),
        _ => Color32::from_rgb(155, 91, 181),
    };
    painter.circle_filled(rect.center(), 14.0, color);
    painter.circle_stroke(rect.center(), 14.0, egui::Stroke::new(1.4_f32, Color32::from_rgb(215, 224, 238)));
    let glyph = match index {
        0 => "SEL", 1 => "L3", 2 => "R3", 3 => "▶",
        4 => "↑", 5 => "→", 6 => "↓", 7 => "←",
        8 => "L2", 9 => "R2", 10 => "L1", 11 => "R1",
        12 => "△", 13 => "○", 14 => "×", _ => "□",
    };
    let size = if index == 0 { 8.0 } else if index >= 12 { 19.0 } else { 10.0 };
    painter.text(rect.center(), egui::Align2::CENTER_CENTER, glyph, egui::FontId::proportional(size), Color32::WHITE);
}

struct SIDDPSX {
    worker: Worker,
    bios: Option<Box<[u8; BIOS_SIZE]>>,
    bios_path_file: PathBuf,
    card_path: PathBuf,
    preferences_path: PathBuf,
    preferences: UiPreferences,
    current_game: Option<PathBuf>,
    status: String,
    texture: Option<TextureHandle>,
    audio_stream: Option<cpal::Stream>,
    gilrs: Option<Gilrs>,
    controller_mapping: ControllerMapping,
    controller_mapping_path: PathBuf,
    gamepad_buttons: Vec<PadButton>,
    capture_target: Option<(usize, BindingKind)>,
    left_axis: (f32, f32),
    right_axis: (f32, f32),
    analog_mode: bool,
    about_open: bool,
    controls_open: bool,
    controller_settings_open: bool,
    settings_open: bool,
    fullscreen: bool,
}

impl SIDDPSX {
    fn new(_cc: &eframe::CreationContext<'_>) -> Self {
        let app_dir = app_data_dir();
        let _ = std::fs::create_dir_all(&app_dir);
        let card_path = app_dir.join("memory_cards").join("Card1.mcd");
        let bios_path_file = app_dir.join("bios_path.txt");
        let preferences_path = app_dir.join("settings.ini");
        let controller_mapping_path = app_dir.join("controller.psxctl");
        let controller_mapping = load_controller_mapping(&controller_mapping_path);
        let preferences = load_ui_preferences(&preferences_path);

        let saved_bios_path = std::fs::read_to_string(&bios_path_file).ok().map(PathBuf::from);
        let bios = saved_bios_path.as_deref().and_then(|path| load_bios(path).ok());

        let audio = create_audio_output();
        let (audio_stream, audio_tx) = match audio {
            Some((stream, sender)) => (Some(stream), Some(sender)),
            None => (None, None),
        };
        let worker = Worker::new(
            card_path.clone(),
            audio_tx,
            preferences.low_power_display,
            preferences.frame_cap_fps,
            preferences.prioritize_emulation,
        );

        let status = if bios.is_some() {
            "BIOS loaded — choose a game from System → Load Game".to_string()
        } else {
            "Choose your PlayStation BIOS from System → Load BIOS".to_string()
        };

        Self {
            worker,
            bios,
            bios_path_file,
            card_path,
            preferences_path,
            preferences,
            current_game: None,
            status,
            texture: None,
            audio_stream,
            gilrs: Gilrs::new().ok(),
            controller_mapping,
            controller_mapping_path,
            gamepad_buttons: Vec::new(),
            capture_target: None,
            left_axis: (0.0, 0.0),
            right_axis: (0.0, 0.0),
            analog_mode: false,
            about_open: false,
            controls_open: false,
            controller_settings_open: false,
            settings_open: false,
            fullscreen: false,
        }
    }

    fn choose_bios(&mut self) {
        let Some(path) = rfd::FileDialog::new()
            .add_filter("PlayStation BIOS", &["bin", "BIN"])
            .set_title("Choose your PlayStation BIOS")
            .pick_file()
        else {
            return;
        };

        match load_bios(&path) {
            Ok(bios) => {
                let _ = std::fs::write(&self.bios_path_file, path.to_string_lossy().as_bytes());
                self.bios = Some(bios);
                self.status = format!("BIOS ready: {}", path.display());
            }
            Err(error) => self.status = format!("BIOS error: {error:#}"),
        }
    }

    fn choose_game(&mut self) {
        if self.bios.is_none() {
            self.status = "Load a PlayStation BIOS first.".into();
            return;
        }

        let Some(path) = rfd::FileDialog::new()
            .add_filter("PlayStation games", &["cue", "bin", "img", "iso", "mdf", "exe", "ps-exe"])
            .set_title("Choose a PS1 game")
            .pick_file()
        else {
            return;
        };
        self.start_game(Some(path));
    }

    fn start_bios(&mut self) {
        self.start_game(None);
    }

    fn start_game(&mut self, game: Option<PathBuf>) {
        let Some(bios) = self.bios.as_deref() else {
            self.status = "Load a PlayStation BIOS first.".into();
            return;
        };

        match catch_unwind(AssertUnwindSafe(|| build_system(bios, game.as_deref(), &self.card_path))) {
            Ok(Ok(system)) => {
                let label = game.as_ref().map_or_else(|| "PlayStation BIOS".to_string(), |p| p.file_name().unwrap_or_default().to_string_lossy().into_owned());
                self.worker.start(system);
                self.current_game = game;
                self.texture = None;
                self.status = format!("Running: {label}");
            }
            Ok(Err(error)) => self.status = format!("Could not start game: {error:#}"),
            Err(payload) => self.status = format!("Game load stopped safely: {}", panic_reason(payload.as_ref())),
        }
    }

    fn save_preferences(&self) {
        save_ui_preferences(&self.preferences_path, self.preferences);
    }

    fn stop(&mut self) {
        self.worker.stop();
        self.current_game = None;
        self.texture = None;
        self.status = "Stopped".into();
    }

    fn restart(&mut self) {
        self.start_game(self.current_game.clone());
    }

    fn save_controller_mapping(&self) {
        if let Err(error) = write_controller_mapping(&self.controller_mapping_path, self.controller_mapping) {
            eprintln!("Could not save controller mapping: {error:#}");
        }
    }

    fn load_controller_preset(&mut self, path: &Path) {
        match std::fs::read_to_string(path).map_err(anyhow::Error::from).and_then(|text| parse_controller_mapping(&text)) {
            Ok(mapping) => {
                self.controller_mapping = mapping;
                self.save_controller_mapping();
                self.status = format!("Controller preset loaded: {}", path.file_name().unwrap_or_default().to_string_lossy());
            }
            Err(error) => self.status = format!("Could not load controller preset: {error:#}"),
        }
    }

    fn save_controller_preset(&mut self, path: &Path) {
        match write_controller_mapping(path, self.controller_mapping) {
            Ok(()) => self.status = format!("Controller preset saved: {}", path.display()),
            Err(error) => self.status = format!("Could not save controller preset: {error:#}"),
        }
    }

    fn poll_controller(&mut self) {
        let mut events = Vec::new();
        if let Some(gilrs) = &mut self.gilrs {
            while let Some(event) = gilrs.next_event() {
                events.push(event.event);
            }
        }
        let mut mapping_changed = false;
        for event in events {
            match event {
                EventType::ButtonPressed(button, _) => {
                    if !self.gamepad_buttons.contains(&button) { self.gamepad_buttons.push(button); }
                    if let Some((index, BindingKind::Gamepad)) = self.capture_target {
                        self.controller_mapping.gamepad[index] = Some(button);
                        self.capture_target = None;
                        mapping_changed = true;
                    }
                }
                EventType::ButtonReleased(button, _) => self.gamepad_buttons.retain(|pressed| *pressed != button),
                EventType::ButtonChanged(button, value, _) => {
                    if value > 0.5 {
                        if !self.gamepad_buttons.contains(&button) { self.gamepad_buttons.push(button); }
                    } else {
                        self.gamepad_buttons.retain(|pressed| *pressed != button);
                    }
                }
                EventType::ButtonRepeated(button, _) => {
                    if !self.gamepad_buttons.contains(&button) { self.gamepad_buttons.push(button); }
                }
                EventType::AxisChanged(PadAxis::LeftStickX, value, _) => self.left_axis.0 = value,
                EventType::AxisChanged(PadAxis::LeftStickY, value, _) => self.left_axis.1 = value,
                EventType::AxisChanged(PadAxis::RightStickX, value, _) => self.right_axis.0 = value,
                EventType::AxisChanged(PadAxis::RightStickY, value, _) => self.right_axis.1 = value,
                _ => {}
            }
        }
        if mapping_changed { self.save_controller_mapping(); }
    }

    fn update_input(&mut self, ctx: &egui::Context) {
        self.poll_controller();
        if let Some((index, BindingKind::Keyboard)) = self.capture_target {
            let captured = ctx.input(|input| input.events.iter().find_map(|event| match event {
                egui::Event::Key { key, pressed: true, repeat: false, .. } => Some(*key),
                _ => None,
            }));
            if let Some(key) = captured {
                self.controller_mapping.keyboard[index] = Some(key);
                self.capture_target = None;
                self.save_controller_mapping();
            }
        }

        let mapping = self.controller_mapping;
        let gamepad_buttons = &self.gamepad_buttons;
        let mut pressed = 0u16;
        ctx.input(|input| {
            for index in 0..16 {
                let keyboard_pressed = mapping.keyboard[index].is_some_and(|key| input.key_down(key));
                let gamepad_pressed = mapping.gamepad[index].is_some_and(|button| gamepad_buttons.contains(&button));
                if keyboard_pressed || gamepad_pressed { pressed |= 1 << index; }
            }
        });

        let deadzone = f32::from(self.preferences.controller_deadzone) / 100.0;
        let left_x = apply_stick_deadzone(self.left_axis.0, deadzone);
        let left_y_raw = self.left_axis.1 * if self.preferences.invert_left_y { -1.0 } else { 1.0 };
        let left_y = apply_stick_deadzone(left_y_raw, deadzone);
        let right_x = apply_stick_deadzone(self.right_axis.0, deadzone);
        let right_y_raw = self.right_axis.1 * if self.preferences.invert_right_y { -1.0 } else { 1.0 };
        let right_y = apply_stick_deadzone(right_y_raw, deadzone);
        if !self.analog_mode {
            if left_x < 0.0 { pressed |= 1 << 7; }
            if left_x > 0.0 { pressed |= 1 << 5; }
            if left_y < 0.0 { pressed |= 1 << 4; }
            if left_y > 0.0 { pressed |= 1 << 6; }
        }
        let state = PadState {
            buttons: !pressed,
            analog: self.analog_mode,
            left: (axis_byte(left_x, false), axis_byte(left_y, true)),
            right: (axis_byte(right_x, false), axis_byte(right_y, true)),
        };
        self.worker.pad.store(encode_pad_state(state), Ordering::Relaxed);
    }

    fn update_frame(&mut self, ctx: &egui::Context) {
        while let Ok(frame) = self.worker.frame_rx.try_recv() {
            let upload_started = Instant::now();
            let image = egui::ColorImage::from_rgba_unmultiplied(
                frame.buffer.resolution,
                bytemuck::cast_slice(&frame.buffer.rgba),
            );
            if let Some(texture) = &mut self.texture {
                texture.set(image, TextureOptions::NEAREST);
            } else {
                self.texture = Some(ctx.load_texture("psx_frame", image, TextureOptions::NEAREST));
            }
            self.worker.frame_upload_us.store(
                upload_started.elapsed().as_micros().min(u128::from(u64::MAX)) as u64,
                Ordering::Relaxed,
            );
            let _ = self.worker.command_tx.try_send(WorkerCommand::RecycleFrame(frame.buffer));
        }
    }

    fn toggle_pause(&mut self) {
        let paused = !self.worker.paused.load(Ordering::Relaxed);
        self.worker.paused.store(paused, Ordering::Relaxed);
        self.status = if paused { "Paused".into() } else { "Running".into() };
    }
}

impl eframe::App for SIDDPSX {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        if ctx.input(|input| input.modifiers.ctrl && input.key_pressed(egui::Key::F3)) {
            self.toggle_pause();
        }
        if ctx.input(|input| input.modifiers.ctrl && input.key_pressed(egui::Key::F4)) {
            let current = self.worker.frame_cap_fps.load(Ordering::Relaxed);
            let next = if current == 0 { 60 } else { 0 };
            self.worker.frame_cap_fps.store(next, Ordering::Relaxed);
            self.preferences.frame_cap_fps = next;
            self.save_preferences();
        }
        if ctx.input(|input| input.modifiers.ctrl && input.key_pressed(egui::Key::Tab)) {
            self.analog_mode = !self.analog_mode;
        }

        self.update_input(ctx);
        while let Ok(message) = self.worker.status_rx.try_recv() {
            self.status = message;
            self.current_game = None;
            self.texture = None;
        }
        self.update_frame(ctx);

        egui::TopBottomPanel::top("main_menu").show(ctx, |ui| {
            egui::MenuBar::new().ui(ui, |ui| {
                ui.menu_button("System", |ui| {
                    if ui.button("Load BIOS…").clicked() {
                        self.choose_bios();
                        ui.close();
                    }
                    if ui.add_enabled(self.bios.is_some(), egui::Button::new("Load Game…")).clicked() {
                        self.choose_game();
                        ui.close();
                    }
                    if ui.add_enabled(self.bios.is_some(), egui::Button::new("Start BIOS")).clicked() {
                        self.start_bios();
                        ui.close();
                    }
                    if ui.add_enabled(self.bios.is_some(), egui::Button::new("Restart")).clicked() {
                        self.restart();
                        ui.close();
                    }
                    if ui.button("Stop").clicked() {
                        self.stop();
                        ui.close();
                    }
                    ui.separator();
                    if ui.button("Exit").clicked() {
                        ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                    }
                });

                ui.menu_button("Settings", |ui| {
                    if ui.button("Display & Performance…").clicked() {
                        self.settings_open = true;
                        ui.close();
                    }
                    ui.separator();
                    let mut frame_cap_fps = self.worker.frame_cap_fps.load(Ordering::Relaxed);
                    egui::ComboBox::from_id_salt("sidd_psx_frame_cap")
                        .selected_text(if frame_cap_fps == 0 {
                            "Uncapped — maximum speed".to_string()
                        } else {
                            format!("{frame_cap_fps} FPS")
                        })
                        .show_ui(ui, |ui| {
                            for (value, label) in [
                                (30, "30 FPS"), (50, "50 FPS"),
                                (60, "60 FPS — NTSC / audio"), (75, "75 FPS"),
                                (90, "90 FPS"), (120, "120 FPS"), (144, "144 FPS"),
                                (240, "240 FPS"), (0, "Uncapped — maximum speed"),
                            ] {
                                ui.selectable_value(&mut frame_cap_fps, value, label);
                            }
                        });
                    if frame_cap_fps != 0 {
                        ui.horizontal(|ui| {
                            ui.label("Custom cap:");
                            ui.add(egui::DragValue::new(&mut frame_cap_fps).range(1..=1000).suffix(" FPS"));
                        });
                    }
                    if frame_cap_fps != self.worker.frame_cap_fps.load(Ordering::Relaxed) {
                        self.worker.frame_cap_fps.store(frame_cap_fps, Ordering::Relaxed);
                        self.preferences.frame_cap_fps = frame_cap_fps;
                        self.save_preferences();
                    }
                    ui.label(if frame_cap_fps == 60 {
                        "Audio synchronized at NTSC speed."
                    } else {
                        "Audio muted outside 60 FPS to preserve correct sample timing."
                    });
                    if ui.button("Controller Settings…").clicked() {
                        self.controller_settings_open = true;
                        ui.close();
                    }
                    let mut show_vram = self.worker.show_vram.load(Ordering::Relaxed);
                    if ui.checkbox(&mut show_vram, "Show VRAM").changed() {
                        self.worker.show_vram.store(show_vram, Ordering::Relaxed);
                        self.texture = None;
                    }
                    let mut low_power = self.worker.low_power.load(Ordering::Relaxed);
                    if ui.checkbox(&mut low_power, "Low-power display (skip alternate frames)").changed() {
                        self.worker.low_power.store(low_power, Ordering::Relaxed);
                        self.preferences.low_power_display = low_power;
                        self.save_preferences();
                    }
                    ui.checkbox(&mut self.analog_mode, "Analog controller mode");
                    if ui.button("Fullscreen").clicked() {
                        self.fullscreen = !self.fullscreen;
                        ctx.send_viewport_cmd(egui::ViewportCommand::Fullscreen(self.fullscreen));
                        ui.close();
                    }
                });

                ui.menu_button("Help", |ui| {
                    if ui.button("Controls").clicked() {
                        self.controls_open = true;
                        ui.close();
                    }
                    if ui.button("About SIDD PSX").clicked() {
                        self.about_open = true;
                        ui.close();
                    }
                    ui.hyperlink_to("Source code", "https://github.com/siddop422/doom-remake");
                });
            });
        });

        egui::CentralPanel::default()
            .frame(egui::Frame::NONE.fill(Color32::BLACK))
            .show(ctx, |ui| {
                ui.centered_and_justified(|ui| {
                    if let Some(texture) = &self.texture {
                        let available = ui.available_size();
                        let source = texture.size();
                        let source_size = egui::vec2(source[0] as f32, source[1] as f32);
                        let mut size = available;
                        if self.preferences.keep_aspect {
                            let fit = (available.x / source_size.x)
                                .min(available.y / source_size.y)
                                .max(0.05);
                            let scale = if self.preferences.integer_scale && fit >= 1.0 {
                                fit.floor()
                            } else {
                                fit
                            };
                            size = source_size * scale;
                        }
                        let image = egui::Image::from_texture(
                            egui::load::SizedTexture::new(texture.id(), size),
                        );
                        ui.add(image);
                    } else {
                        ui.vertical_centered(|ui| {
                            ui.heading(egui::RichText::new("SIDD PSX").size(36.0).strong());
                            ui.add_space(8.0);
                            ui.label("Native Rust PlayStation emulator");
                            ui.add_space(20.0);
                            ui.label("System → Load BIOS…");
                            ui.label("System → Load Game…");
                            ui.add_space(12.0);
                            ui.label("CUE / BIN / EXE / PS-EXE");
                        });
                    }
                });
            });

        egui::TopBottomPanel::bottom("status_bar").show(ctx, |ui| {
            ui.horizontal(|ui| {
                ui.label(&self.status);
                ui.separator();
                let frame_cap = self.worker.frame_cap_fps.load(Ordering::Relaxed);
                ui.label(if frame_cap == 0 { "Frame cap: OFF" } else { "Frame cap:" });
                if frame_cap != 0 {
                    ui.label(format!("{frame_cap} FPS"));
                }
                if self.bios.is_some() {
                    ui.colored_label(Color32::LIGHT_GREEN, "BIOS READY");
                } else {
                    ui.colored_label(Color32::YELLOW, "NO BIOS");
                }
                if self.audio_stream.is_none() {
                    ui.separator();
                    ui.colored_label(Color32::YELLOW, "AUDIO DEVICE UNAVAILABLE");
                }
                if self.preferences.show_performance {
                    let work_us = self.worker.frame_work_us.load(Ordering::Relaxed);
                    let average_us = self.worker.frame_average_us.load(Ordering::Relaxed);
                    let upload_us = self.worker.frame_upload_us.load(Ordering::Relaxed);
                    let dropped = self.worker.dropped_frames.load(Ordering::Relaxed);
                    if work_us > 0 {
                        let throughput_fps = 1_000_000.0 / average_us.max(1) as f32;
                        ui.separator();
                        ui.label(format!(
                            "Core: {:.1} ms last / {:.1} ms avg · ~{throughput_fps:.1} max FPS · upload {:.1} ms · {dropped} dropped",
                            work_us as f32 / 1000.0,
                            average_us as f32 / 1000.0,
                            upload_us as f32 / 1000.0
                        ));
                    }
                }
            });
        });

        if self.settings_open {
            let old_preferences = self.preferences;
            let mut selected_size = WINDOW_SIZES
                .iter()
                .position(|(w, h)| *w == self.preferences.window_width && *h == self.preferences.window_height)
                .unwrap_or(1);
            let mut keep_aspect = self.preferences.keep_aspect;
            let mut integer_scale = self.preferences.integer_scale;
            let mut show_performance = self.preferences.show_performance;
            let mut low_power_display = self.worker.low_power.load(Ordering::Relaxed);
            let mut use_vulkan = self.preferences.use_vulkan;
            let mut vsync = self.preferences.vsync;
            let mut prioritize_emulation = self.preferences.prioritize_emulation;
            let mut frame_cap_fps = self.worker.frame_cap_fps.load(Ordering::Relaxed);

            egui::Window::new("Display & Performance Settings")
                .open(&mut self.settings_open)
                .resizable(false)
                .default_width(360.0)
                .show(ctx, |ui| {
                    ui.heading("Display output");
                    ui.label("Window size (desktop output resolution)");
                    egui::ComboBox::from_id_salt("sidd_psx_window_size")
                        .selected_text(format!(
                            "{} × {}",
                            WINDOW_SIZES[selected_size].0,
                            WINDOW_SIZES[selected_size].1
                        ))
                        .show_ui(ui, |ui| {
                            for (index, (width, height)) in WINDOW_SIZES.iter().enumerate() {
                                ui.selectable_value(
                                    &mut selected_size,
                                    index,
                                    format!("{width} × {height}"),
                                );
                            }
                        });
                    ui.checkbox(&mut keep_aspect, "Preserve the game's aspect ratio");
                    ui.checkbox(&mut integer_scale, "Integer pixel scaling (sharper pixels)");
                    ui.label("PS1 games still render at their original hardware resolution. These options control the desktop window and how the native image is displayed.");
                    ui.separator();

                    ui.heading("Graphics output backend");
                    egui::ComboBox::from_id_salt("sidd_psx_graphics_backend")
                        .selected_text(if use_vulkan { "Vulkan (wgpu)" } else { "OpenGL (Glow)" })
                        .show_ui(ui, |ui| {
                            ui.selectable_value(&mut use_vulkan, false, "OpenGL (Glow)");
                            ui.selectable_value(&mut use_vulkan, true, "Vulkan (wgpu)");
                        });
                    ui.label("This backend draws the desktop emulator window only. PS1 graphics are still produced by the current software renderer.");
                    ui.label("Graphics backend changes require restarting SIDD PSX.");
                    ui.separator();

                    ui.heading("Emulation frame rate");
                    ui.horizontal(|ui| {
                        ui.label("Frame cap:");
                        if frame_cap_fps == 0 {
                            ui.strong("Uncapped");
                        } else {
                            ui.add(egui::DragValue::new(&mut frame_cap_fps).range(1..=1000).suffix(" FPS"));
                        }
                        if ui.button("Uncap").clicked() { frame_cap_fps = 0; }
                    });
                    ui.label("60 FPS matches NTSC timing. Higher caps run emulation faster than real time; uncapped removes frame pacing.");
                    ui.separator();

                    ui.heading("Performance");
                    ui.checkbox(&mut low_power_display, "Low-power display (present every other frame)");
                    ui.checkbox(&mut show_performance, "Show core frame-time / speed meter");
                    ui.checkbox(&mut prioritize_emulation, "Prioritize emulation thread (Windows; restart required)");
                    ui.checkbox(&mut vsync, "Vertical sync (restart required)");
                    ui.label("Audio is synchronized at 60 FPS and muted at other caps to avoid incorrect sample timing.");
                    ui.label("The emulator thread uses the normal Windows scheduler across all available cores. The MIPS instruction stream is sequential.");
                    ui.separator();
                    ui.horizontal(|ui| {
                        ui.label("Current speed:");
                        let work_us = self.worker.frame_work_us.load(Ordering::Relaxed);
                        if work_us > 0 {
                            let speed = (16_667.0_f32 / work_us as f32) * 100.0;
                            ui.strong(format!("{speed:.0}%"));
                        } else {
                            ui.strong("Waiting for a game");
                        }
                    });
                });

            let (new_width, new_height) = WINDOW_SIZES[selected_size];
            self.preferences.window_width = new_width;
            self.preferences.window_height = new_height;
            self.preferences.keep_aspect = keep_aspect;
            self.preferences.integer_scale = integer_scale;
            self.preferences.low_power_display = low_power_display;
            self.preferences.show_performance = show_performance;
            self.preferences.use_vulkan = use_vulkan;
            self.preferences.vsync = vsync;
            self.preferences.prioritize_emulation = prioritize_emulation;
            self.preferences.frame_cap_fps = frame_cap_fps.min(1000);
            self.worker.frame_cap_fps.store(self.preferences.frame_cap_fps, Ordering::Relaxed);
            self.worker.low_power.store(low_power_display, Ordering::Relaxed);

            if self.preferences != old_preferences {
                if self.preferences.window_width != old_preferences.window_width
                    || self.preferences.window_height != old_preferences.window_height
                {
                    ctx.send_viewport_cmd(egui::ViewportCommand::InnerSize(egui::vec2(
                        self.preferences.window_width as f32,
                        self.preferences.window_height as f32,
                    )));
                }
                self.save_preferences();
            }
        }

        if self.about_open {
            egui::Window::new("About SIDD PSX")
                .open(&mut self.about_open)
                .resizable(false)
                .show(ctx, |ui| {
                    ui.heading("SIDD PSX");
                    ui.label("A native desktop PlayStation emulator written in Rust.");
                    ui.separator();
                    ui.label("Project and branding: Sidd");
                    ui.label("Development assistance: ChatGPT (OpenAI)");
                    ui.label("Emulation engine: StarPSX by Anjishnu Banerjee and contributors");
                    ui.hyperlink_to("StarPSX source", "https://github.com/kaezrr/starpsx");
                    ui.label("License: GPLv3");
                    ui.label("Unofficial project. Not affiliated with Sony.");
                });
        }


        if self.controller_settings_open {
            // Use a local open flag so this closure can safely mutate controller settings.
            let mut controller_window_open = self.controller_settings_open;
            let old_deadzone = self.preferences.controller_deadzone;
            let old_invert_left_y = self.preferences.invert_left_y;
            let old_invert_right_y = self.preferences.invert_right_y;
            egui::Window::new("Controller Mapping & Presets")
                .open(&mut controller_window_open)
                .resizable(true)
                .default_size(egui::vec2(700.0, 650.0))
                .show(ctx, |ui| {
                    ui.heading("Map every PlayStation button");
                    ui.label("Set a keyboard key and gamepad button independently for each PS1 function.");
                    ui.label("The same physical input can be assigned to multiple functions.");
                    ui.horizontal_wrapped(|ui| {
                        if ui.button("Save preset…").clicked() {
                            let directory = app_data_dir().join("controller_presets");
                            let _ = std::fs::create_dir_all(&directory);
                            if let Some(path) = rfd::FileDialog::new()
                                .add_filter("SIDD PSX controller preset", &["psxctl"])
                                .set_directory(&directory)
                                .set_file_name("MyController.psxctl")
                                .save_file()
                            {
                                self.save_controller_preset(&path);
                            }
                        }
                        if ui.button("Load preset…").clicked() {
                            let directory = app_data_dir().join("controller_presets");
                            if let Some(path) = rfd::FileDialog::new()
                                .add_filter("SIDD PSX controller preset", &["psxctl"])
                                .set_directory(&directory)
                                .pick_file()
                            {
                                self.load_controller_preset(&path);
                            }
                        }
                        if ui.button("Export…").clicked() {
                            if let Some(path) = rfd::FileDialog::new()
                                .add_filter("SIDD PSX controller preset", &["psxctl"])
                                .set_file_name("SIDD-PSX-Controller.psxctl")
                                .save_file()
                            {
                                self.save_controller_preset(&path);
                            }
                        }
                        if ui.button("Import…").clicked() {
                            if let Some(path) = rfd::FileDialog::new()
                                .add_filter("SIDD PSX controller preset", &["psxctl"])
                                .pick_file()
                            {
                                self.load_controller_preset(&path);
                            }
                        }
                        if ui.button("Reset defaults").clicked() {
                            self.controller_mapping = ControllerMapping::default();
                            self.capture_target = None;
                            self.save_controller_mapping();
                        }
                    });
                    ui.separator();

                    if let Some((index, kind)) = self.capture_target {
                        let device = match kind {
                            BindingKind::Keyboard => "keyboard key",
                            BindingKind::Gamepad => "gamepad button",
                        };
                        ui.colored_label(Color32::YELLOW, format!("Press the {device} for {}…", PSX_BUTTON_NAMES[index]));
                        if ui.button("Cancel binding").clicked() {
                            self.capture_target = None;
                        }
                        ui.separator();
                    }

                    egui::ScrollArea::vertical().max_height(430.0).show(ui, |ui| {
                        egui::Grid::new("sidd_psx_controller_mapping_grid")
                            .num_columns(4)
                            .striped(true)
                            .show(ui, |ui| {
                                ui.strong("PS1 function");
                                ui.strong("Keyboard");
                                ui.strong("Gamepad");
                                ui.strong("Status");
                                ui.end_row();

                                for index in 0..16 {
                                    ui.horizontal(|ui| {
                                        paint_psx_button_icon(ui, index);
                                        ui.label(PSX_BUTTON_NAMES[index]);
                                    });

                                    let keyboard_name = self.controller_mapping.keyboard[index]
                                        .map(|key| format!("{key:?}"))
                                        .unwrap_or_else(|| "Unassigned".to_string());
                                    ui.vertical(|ui| {
                                        ui.label(keyboard_name);
                                        let waiting = self.capture_target == Some((index, BindingKind::Keyboard));
                                        if ui.button(if waiting { "Press a key…" } else { "Set key…" }).clicked() {
                                            self.capture_target = Some((index, BindingKind::Keyboard));
                                        }
                                        if ui.small_button("Clear").clicked() {
                                            self.controller_mapping.keyboard[index] = None;
                                            self.capture_target = None;
                                            self.save_controller_mapping();
                                        }
                                    });

                                    let gamepad_name = self.controller_mapping.gamepad[index]
                                        .map(|button| format!("{button:?}"))
                                        .unwrap_or_else(|| "Unassigned".to_string());
                                    ui.vertical(|ui| {
                                        ui.label(gamepad_name);
                                        let waiting = self.capture_target == Some((index, BindingKind::Gamepad));
                                        if ui.button(if waiting { "Press a button…" } else { "Set button…" }).clicked() {
                                            self.capture_target = Some((index, BindingKind::Gamepad));
                                        }
                                        if ui.small_button("Clear").clicked() {
                                            self.controller_mapping.gamepad[index] = None;
                                            self.capture_target = None;
                                            self.save_controller_mapping();
                                        }
                                    });
                                    ui.label(if self.capture_target.is_some_and(|(target, _)| target == index) { "Listening…" } else { "" });
                                    ui.end_row();
                                }
                            });
                    });

                    ui.separator();
                    ui.heading("Analog stick calibration");
                    ui.add(
                        egui::Slider::new(&mut self.preferences.controller_deadzone, 5..=95)
                            .suffix("%")
                            .text("Stick deadzone"),
                    );
                    ui.checkbox(&mut self.preferences.invert_left_y, "Invert left stick Y axis");
                    ui.checkbox(&mut self.preferences.invert_right_y, "Invert right stick Y axis");
                    ui.checkbox(&mut self.analog_mode, "Enable analog controller mode");
                    ui.label("Button icons are drawn using egui vector shapes and text. No image assets are loaded.");
                });
            self.controller_settings_open = controller_window_open;
            if self.preferences.controller_deadzone != old_deadzone
                || self.preferences.invert_left_y != old_invert_left_y
                || self.preferences.invert_right_y != old_invert_right_y
            {
                self.save_preferences();
            }
        }

        if self.controls_open {
            egui::Window::new("Controls")
                .open(&mut self.controls_open)
                .resizable(false)
                .show(ctx, |ui| {
                    egui::Grid::new("control_grid").striped(true).show(ui, |ui| {
                        ui.label("PS1 button"); ui.label("Keyboard"); ui.end_row();
                        ui.label("D-pad"); ui.label("Arrow keys"); ui.end_row();
                        ui.label("Cross / Circle"); ui.label("K / L"); ui.end_row();
                        ui.label("Triangle / Square"); ui.label("I / J"); ui.end_row();
                        ui.label("L1 / R1"); ui.label("Q / E"); ui.end_row();
                        ui.label("L2 / R2"); ui.label("1 / 3"); ui.end_row();
                        ui.label("Select / Start"); ui.label("Backspace / Enter"); ui.end_row();
                        ui.label("Pause / Toggle 60 FPS and uncapped"); ui.label("Ctrl+F3 / Ctrl+F4"); ui.end_row();
                        ui.label("Toggle Analog Mode"); ui.label("Ctrl+Tab"); ui.end_row();
                    });
                    ui.label("USB gamepads are also supported.");
                });
        }

        let running = !self.worker.paused.load(Ordering::Relaxed);
        ctx.request_repaint_after(if running { Duration::from_millis(16) } else { Duration::from_millis(50) });
    }
}

impl Drop for SIDDPSX {
    fn drop(&mut self) {
        let _ = self.worker.command_tx.send(WorkerCommand::Shutdown);
    }
}

fn write_diagnostic_log(message: &str) {
    use std::io::Write as _;
    const MAX_LOG_BYTES: u64 = 1024 * 1024;

    let path = app_data_dir().join("startup.log");
    if let Some(parent) = path.parent() {
        let _ = std::fs::create_dir_all(parent);
    }

    // Keep the newest log plus one backup so a long-running emulator cannot
    // grow its diagnostic file without bound.
    if std::fs::metadata(&path).is_ok_and(|metadata| metadata.len() >= MAX_LOG_BYTES) {
        let backup = path.with_file_name("startup.log.1");
        let _ = std::fs::remove_file(&backup);
        let _ = std::fs::rename(&path, backup);
    }

    if let Ok(mut file) = std::fs::OpenOptions::new().create(true).append(true).open(path) {
        let elapsed = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .unwrap_or_default()
            .as_secs();
        let _ = writeln!(file, "[{elapsed}] {message}");
    }
}

fn install_panic_file_logger() {
    let previous = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        let location = info.location().map_or_else(
            || "unknown location".to_string(),
            |location| format!("{}:{}", location.file(), location.line()),
        );
        write_diagnostic_log(&format!("PANIC at {location}: {info}"));
        previous(info);
    }));
}

fn run_native_with_renderer(renderer: eframe::Renderer, preferences: UiPreferences) -> eframe::Result {
    let options = eframe::NativeOptions {
        centered: true,
        renderer,
        vsync: preferences.vsync,
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([
                preferences.window_width as f32,
                preferences.window_height as f32,
            ])
            .with_min_inner_size([512.0, 384.0]),
        ..Default::default()
    };

    eframe::run_native(
        "SIDD PSX",
        options,
        Box::new(|cc| Ok(Box::new(SIDDPSX::new(cc)))),
    )
}

fn main() -> eframe::Result {
    install_panic_file_logger();
    let preferences = load_ui_preferences(&app_data_dir().join("settings.ini"));
    let prefer_wgpu = preferences.use_vulkan;
    let (primary, fallback) = if prefer_wgpu {
        (eframe::Renderer::Wgpu, eframe::Renderer::Glow)
    } else {
        (eframe::Renderer::Glow, eframe::Renderer::Wgpu)
    };

    // Never let a stale/broken renderer preference prevent the app from
    // opening. Try the selected backend first, then the other supported one.
    if prefer_wgpu {
        unsafe { std::env::set_var("WGPU_BACKEND", "dx12,vulkan"); }
    }
    write_diagnostic_log(&format!(
        "Starting SIDD PSX v{} on {} ({}). Preferred renderer: {}.",
        env!("CARGO_PKG_VERSION"),
        std::env::consts::OS,
        std::env::consts::ARCH,
        if prefer_wgpu { "WGPU/Vulkan" } else { "OpenGL" }
    ));
    let first = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        run_native_with_renderer(primary, preferences)
    }));

    match first {
        Ok(Ok(())) => Ok(()),
        Ok(Err(error)) => {
            write_diagnostic_log(&format!(
                "Preferred renderer failed: {error}. Trying {}.",
                if prefer_wgpu { "OpenGL" } else { "WGPU/Vulkan" }
            ));
            if !prefer_wgpu {
                unsafe { std::env::set_var("WGPU_BACKEND", "dx12,vulkan"); }
            }
            match std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
                run_native_with_renderer(fallback, preferences)
            })) {
                Ok(Ok(())) => Ok(()),
                Ok(Err(fallback_error)) => {
                    write_diagnostic_log(&format!("Fallback renderer also failed: {fallback_error}."));
                    panic!("SIDD PSX could not initialize either graphics backend. See startup.log in %LOCALAPPDATA%\\SIDD PSX.");
                }
                Err(payload) => {
                    write_diagnostic_log(&format!("Fallback renderer panicked: {}", panic_reason(payload.as_ref())));
                    std::panic::resume_unwind(payload)
                }
            }
        }
        Err(payload) => {
            write_diagnostic_log(&format!(
                "Preferred renderer panicked: {}. Trying {}.",
                panic_reason(payload.as_ref()),
                if prefer_wgpu { "OpenGL" } else { "WGPU/Vulkan" }
            ));
            if !prefer_wgpu {
                unsafe { std::env::set_var("WGPU_BACKEND", "dx12,vulkan"); }
            }
            match std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
                run_native_with_renderer(fallback, preferences)
            })) {
                Ok(Ok(())) => Ok(()),
                Ok(Err(error)) => {
                    write_diagnostic_log(&format!("Fallback renderer failed: {error}."));
                    panic!("SIDD PSX could not initialize either graphics backend. See startup.log in %LOCALAPPDATA%\\SIDD PSX.");
                }
                Err(fallback_payload) => {
                    write_diagnostic_log(&format!("Fallback renderer panicked: {}", panic_reason(fallback_payload.as_ref())));
                    std::panic::resume_unwind(fallback_payload)
                }
            }
        }
    }
}


#[cfg(test)]
mod performance_control_tests {
    use super::{PadState, decode_pad_state, encode_pad_state};

    #[test]
    fn atomic_controller_snapshot_round_trips_every_field() {
        let state = PadState {
            buttons: 0xA55A,
            analog: true,
            left: (0x12, 0x34),
            right: (0x56, 0x78),
        };
        assert_eq!(decode_pad_state(encode_pad_state(state)), state);
    }

    #[test]
    fn default_controller_snapshot_keeps_all_buttons_released() {
        let state = PadState::default();
        assert_eq!(decode_pad_state(encode_pad_state(state)).buttons, 0xFFFF);
    }
}


#[cfg(test)]
mod portable_mode_tests {
    use super::portable_data_dir;
    use std::fs;

    #[test]
    fn portable_marker_selects_data_folder_next_to_executable() {
        let root = std::env::temp_dir().join(format!(
            "sidd-psx-portable-test-{}",
            std::process::id()
        ));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(&root).expect("create temporary application directory");
        let executable = root.join("SIDD-PSX.exe");

        assert_eq!(portable_data_dir(&executable), None);

        fs::write(root.join("portable.flag"), "SIDD PSX portable mode\n")
            .expect("write portable marker");
        assert_eq!(
            portable_data_dir(&executable),
            Some(root.join("PortableData"))
        );

        fs::remove_dir_all(root).expect("remove temporary application directory");
    }
}
