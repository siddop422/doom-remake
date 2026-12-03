#include "n64_core.hpp"
#include "logger.hpp"
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sidd64 {
N64Core* N64Core::active_ = nullptr;

namespace {
std::string to_utf8(const std::filesystem::path& path) {
    const auto value = path.u8string();
    return std::string(reinterpret_cast<const char*>(value.data()), value.size());
}
std::string trim_option(std::string value) {
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t");
    return value.substr(first, last - first + 1);
}
CoreOption parse_option(const retro_variable& variable) {
    CoreOption option;
    if (!variable.key || !variable.value) return option;
    option.key = variable.key;
    const std::string definition(variable.value);
    const auto semicolon = definition.find(';');
    if (semicolon == std::string::npos) {
        option.description = option.key;
        option.values.push_back(trim_option(definition));
    } else {
        option.description = trim_option(definition.substr(0, semicolon));
        const std::string values = definition.substr(semicolon + 1);
        std::size_t start = 0;
        while (start <= values.size()) {
            const auto end = values.find('|', start);
            auto value = trim_option(values.substr(start, end == std::string::npos ? std::string::npos : end - start));
            if (!value.empty()) option.values.push_back(std::move(value));
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
    if (!option.values.empty()) option.value = option.values.front();
    if (option.description.empty()) option.description = option.key;
    return option;
}
#pragma pack(push, 1)
struct SaveStateHeader {
    char magic[8] = {'S','I','D','D','6','4','S','T'};
    std::uint32_t version = 1;
    std::uint32_t crc1 = 0;
    std::uint32_t crc2 = 0;
    std::uint64_t payload_size = 0;
};
#pragma pack(pop)
bool extract_embedded_core(const std::filesystem::path& destination, std::string& error) {
#ifdef SIDD64_HAS_EMBEDDED_CORE
    const HMODULE executable = GetModuleHandleW(nullptr);
    const HRSRC resource = executable ? FindResourceW(executable, MAKEINTRESOURCEW(101), MAKEINTRESOURCEW(10)) : nullptr;
    if (!resource) {
        error = "The embedded N64 core resource is missing from this executable.";
        return false;
    }
    const DWORD resource_size = SizeofResource(executable, resource);
    const HGLOBAL loaded = LoadResource(executable, resource);
    const void* bytes = loaded ? LockResource(loaded) : nullptr;
    if (!bytes || resource_size == 0) {
        error = "The embedded N64 core resource could not be read.";
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(destination.parent_path(), ec);
    if (ec) {
        error = "Could not create the local core cache: " + ec.message();
        return false;
    }
    const auto temporary = destination.wstring() + L".tmp";
    {
        std::ofstream output(std::filesystem::path(temporary), std::ios::binary | std::ios::trunc);
        if (!output) {
            error = "Could not create the extracted N64 core file.";
            return false;
        }
        output.write(static_cast<const char*>(bytes), static_cast<std::streamsize>(resource_size));
        output.flush();
        if (!output.good()) {
            error = "The embedded N64 core could not be written completely.";
            return false;
        }
    }
    std::filesystem::remove(destination, ec);
    ec.clear();
    std::filesystem::rename(std::filesystem::path(temporary), destination, ec);
    if (ec) {
        std::filesystem::remove(std::filesystem::path(temporary));
        error = "Could not finish extracting the embedded N64 core: " + ec.message();
        return false;
    }
    logger().info("Extracted embedded N64 core to " + to_utf8(destination));
    return true;
#else
    (void)destination;
    error = "The bundled N64 core is missing. This build has no embedded core resource.";
    return false;
#endif
}

} // namespace

N64Core::~N64Core() {
    stop_game();
    for (auto*& gamepad : gamepads_) {
        if (gamepad) SDL_CloseGamepad(gamepad);
        gamepad = nullptr;
    }
    if (initialized_ && retro_deinit_) retro_deinit_();
    initialized_ = false;
    if (module_) FreeLibrary(module_);
    module_ = nullptr;
    if (active_ == this) active_ = nullptr;
}

bool N64Core::load(const std::filesystem::path& core_dll,
                   const std::filesystem::path& system_directory,
                   const std::filesystem::path& save_directory,
                   std::string& error) {
    if (available()) return true;
    std::error_code ec;
    system_directory_ = system_directory;
    save_directory_ = save_directory;
    std::filesystem::create_directories(system_directory / "Mupen64plus", ec);
    ec.clear();
    std::filesystem::create_directories(save_directory, ec);
    if (ec) {
        error = "Could not create local core data folders: " + ec.message();
        return false;
    }
    std::filesystem::path resolved_core_dll = core_dll;
    if (!std::filesystem::exists(resolved_core_dll)) {
        std::string extract_error;
        if (!extract_embedded_core(resolved_core_dll, extract_error)) {
            wchar_t temp_path[MAX_PATH]{};
            const DWORD temp_length = GetTempPathW(MAX_PATH, temp_path);
            if (temp_length > 0 && temp_length < MAX_PATH) {
                const auto fallback = std::filesystem::path(temp_path) / L"SIDD64" /
                    L"cores" / L"mupen64plus_next_libretro.dll";
                std::string fallback_error;
                if (extract_embedded_core(fallback, fallback_error))
                    resolved_core_dll = fallback;
                else
                    extract_error += " Fallback extraction also failed: " + fallback_error;
            }
            if (!std::filesystem::exists(resolved_core_dll)) {
                error = extract_error;
                return false;
            }
        }
    }

    module_ = LoadLibraryExW(resolved_core_dll.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module_) {
        error = "Could not load the bundled Mupen64Plus-Next core (Windows error " +
                std::to_string(GetLastError()) + ").";
        return false;
    }
    core_path_utf8_ = to_utf8(resolved_core_dll);
    system_directory_utf8_ = to_utf8(system_directory);
    save_directory_utf8_ = to_utf8(save_directory);
    active_ = this;

    if (!resolve_api(error)) {
        FreeLibrary(module_);
        module_ = nullptr;
        active_ = nullptr;
        return false;
    }

    if (retro_api_version_() != RETRO_API_VERSION) {
        error = "The bundled N64 core uses an incompatible Libretro API version.";
        FreeLibrary(module_);
        module_ = nullptr;
        active_ = nullptr;
        return false;
    }

    retro_set_environment_(&N64Core::environment);
    retro_set_video_refresh_(&N64Core::video_refresh);
    retro_set_audio_sample_(&N64Core::audio_sample);
    retro_set_audio_sample_batch_(&N64Core::audio_sample_batch);
    retro_set_input_poll_(&N64Core::input_poll);
    retro_set_input_state_(&N64Core::input_state);
    retro_init_();
    initialized_ = true;

    retro_system_info info{};
    retro_get_system_info_(&info);
    version_ = std::string(info.library_name ? info.library_name : "N64 core") +
               " " + (info.library_version ? info.library_version : "");
    logger().info("Loaded emulation core: " + version_);
    error.clear();
    return true;
}

bool N64Core::resolve_api(std::string& error) {
#define SIDD64_RESOLVE(name) name##_ = reinterpret_cast<decltype(name##_)>(GetProcAddress(module_, #name)); if (!name##_) { error = "Core DLL is missing export " #name "."; return false; }
    SIDD64_RESOLVE(retro_api_version)
    SIDD64_RESOLVE(retro_set_environment)
    SIDD64_RESOLVE(retro_set_video_refresh)
    SIDD64_RESOLVE(retro_set_audio_sample)
    SIDD64_RESOLVE(retro_set_audio_sample_batch)
    SIDD64_RESOLVE(retro_set_input_poll)
    SIDD64_RESOLVE(retro_set_input_state)
    SIDD64_RESOLVE(retro_init)
    SIDD64_RESOLVE(retro_deinit)
    SIDD64_RESOLVE(retro_get_system_info)
    SIDD64_RESOLVE(retro_get_system_av_info)
    SIDD64_RESOLVE(retro_load_game)
    SIDD64_RESOLVE(retro_unload_game)
    SIDD64_RESOLVE(retro_run)
    SIDD64_RESOLVE(retro_reset)
    SIDD64_RESOLVE(retro_set_controller_port_device)
    SIDD64_RESOLVE(retro_serialize_size)
    SIDD64_RESOLVE(retro_serialize)
    SIDD64_RESOLVE(retro_unserialize)
    retro_cheat_reset_ = reinterpret_cast<decltype(retro_cheat_reset_)>(GetProcAddress(module_, "retro_cheat_reset"));
    retro_cheat_set_ = reinterpret_cast<decltype(retro_cheat_set_)>(GetProcAddress(module_, "retro_cheat_set"));
#undef SIDD64_RESOLVE
    return true;
}

bool N64Core::start_game(const RomLoadResult& image, std::string& error) {
    if (!available()) {
        error = "The N64 core is not ready. Check the bundled core module and open Logs & diagnostics.";
        return false;
    }
    if (!image.ok || !image.normalized_bytes || image.normalized_bytes->empty()) {
        error = "The selected image could not be passed to the N64 core.";
        return false;
    }
    if (image.info.is_64dd_disk && !has_64dd_firmware()) {
        error = "This is a 64DD disk (.ndd), but IPL firmware was not found. Place your legally obtained IPL.n64 at: " +
                firmware_path().string() + ". Ordinary N64 cartridges do not require 64DD firmware.";
        logger().error(error);
        return false;
    }
    stop_game();
    last_core_message_.clear();

    game_bytes_ = image.normalized_bytes;
    game_path_utf8_ = to_utf8(image.info.path);
    game_title_ = image.info.title.empty() ? image.info.path.filename().string() : image.info.title;
    retro_game_info game{};
    game.path = game_path_utf8_.c_str();
    game.data = game_bytes_->data();
    game.size = game_bytes_->size();
    game.meta = nullptr;

    hw_render_ = {};
    hw_context_ready_ = false;
    software_video_warning_ = false;
    pixel_format_ok_ = true;
    if (!retro_load_game_(&game)) {
        game_bytes_.reset();
        const std::string detail = last_core_message_.empty()
            ? "The core did not report a more specific reason."
            : "Core message: " + last_core_message_;
        if (image.info.is_64dd_disk)
            error = "Mupen64Plus-Next rejected this 64DD disk. Verify IPL firmware and the correct disk/cartridge pairing. " + detail;
        else
            error = "Mupen64Plus-Next rejected this cartridge image. Check the ROM dump and core compatibility. This is not a 64DD firmware error. " + detail;
        logger().error(error);
        return false;
    }

    retro_get_system_av_info_(&av_info_);
    if (av_info_.timing.fps > 0.0) fps_ = av_info_.timing.fps;
    if (!pixel_format_ok_) {
        retro_unload_game_();
        game_bytes_.reset();
        error = "The N64 core requested a pixel format this build does not support.";
        return false;
    }
    if (hw_render_.context_reset) {
        hw_render_.context_reset();
        hw_context_ready_ = true;
    }
    for (unsigned port = 0; port < 4; ++port)
        retro_set_controller_port_device_(port, RETRO_DEVICE_JOYPAD);

    close_audio();
    SDL_AudioSpec audio_spec{};
    audio_spec.format = SDL_AUDIO_S16;
    audio_spec.channels = 2;
    audio_spec.freq = static_cast<int>(av_info_.timing.sample_rate > 0.0
        ? av_info_.timing.sample_rate : 44100.0);
    audio_stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                               &audio_spec, nullptr, nullptr);
    if (audio_stream_) {
        SDL_SetAudioStreamGain(audio_stream_, audio_gain_);
        SDL_ResumeAudioStreamDevice(audio_stream_);
    } else logger().warning(std::string("Audio device unavailable: ") + SDL_GetError());

    game_loaded_ = true;
    game_crc1_ = image.info.crc1;
    game_crc2_ = image.info.crc2;
    fps_window_start_ = std::chrono::steady_clock::now();
    frames_in_window_ = 0;
    frame_time_ms_ = 0.0;
    logger().info("Started N64 image: " + game_title_ + " (" + game_path_utf8_ + ")");
    if (!hw_context_ready_) {
        error = "The core loaded the content but did not request an OpenGL hardware context; this build cannot present its frames.";
        stop_game();
        return false;
    }
    error.clear();
    return true;
}

void N64Core::stop_game() {
    if (game_loaded_ && retro_unload_game_) retro_unload_game_();
    game_loaded_ = false;
    game_crc1_ = 0;
    game_crc2_ = 0;
    if (hw_context_ready_ && hw_render_.context_destroy) hw_render_.context_destroy();
    hw_context_ready_ = false;
    close_audio();
    game_bytes_.reset();
    game_path_utf8_.clear();
    game_title_.clear();
}
void N64Core::close_audio() {
    if (audio_stream_) {
        SDL_DestroyAudioStream(audio_stream_);
        audio_stream_ = nullptr;
    }
}
void N64Core::run_frame() {
    if (!game_loaded_ || !retro_run_) return;
    refresh_gamepads();
    const auto started = std::chrono::steady_clock::now();
    retro_run_();
    const auto finished = std::chrono::steady_clock::now();
    frame_time_ms_ = std::chrono::duration<double, std::milli>(finished - started).count();
    ++frames_in_window_;
    if (fps_window_start_ == std::chrono::steady_clock::time_point{})
        fps_window_start_ = finished;
    const auto elapsed = finished - fps_window_start_;
    if (elapsed >= std::chrono::seconds(1)) {
        fps_ = static_cast<double>(frames_in_window_) / std::chrono::duration<double>(elapsed).count();
        frames_in_window_ = 0;
        fps_window_start_ = finished;
    }
}
void N64Core::reset_game() {
    if (game_loaded_ && retro_reset_) retro_reset_();
}
std::filesystem::path N64Core::firmware_path() const {
    return system_directory_ / "Mupen64plus" / "IPL.n64";
}
bool N64Core::has_64dd_firmware() const {
    std::error_code ec;
    const auto path = firmware_path();
    if (!std::filesystem::is_regular_file(path, ec) || ec) return false;
    return std::filesystem::file_size(path, ec) > 0 && !ec;
}
bool N64Core::set_core_option(const std::string& key, const std::string& value) {
    const auto option = std::find_if(core_options_list_.begin(), core_options_list_.end(),
        [&](const CoreOption& item) { return item.key == key; });
    if (option == core_options_list_.end() ||
        std::find(option->values.begin(), option->values.end(), value) == option->values.end()) return false;
    if (option->value == value) return true;
    option->value = value;
    core_options_[key] = value;
    core_options_dirty_ = true;
    return true;
}
void N64Core::set_audio_gain(float gain) {
    audio_gain_ = std::clamp(gain, 0.0f, 1.5f);
    if (audio_stream_) SDL_SetAudioStreamGain(audio_stream_, audio_gain_);
}
void N64Core::set_cheat(unsigned index, bool enabled, const std::string& code) {
    if (game_loaded_ && retro_cheat_set_) retro_cheat_set_(index, enabled, code.c_str());
}
void N64Core::clear_cheats() {
    if (game_loaded_ && retro_cheat_reset_) retro_cheat_reset_();
}
bool N64Core::save_state(unsigned slot, std::string& error) const {
    if (!game_loaded_) { error = "Start a game before saving a state."; return false; }
    const std::size_t size = retro_serialize_size_ ? retro_serialize_size_() : 0;
    if (!size || size > 256u * 1024u * 1024u) { error = "The core reported an invalid state size."; return false; }
    std::vector<std::uint8_t> payload(size);
    if (!retro_serialize_ || !retro_serialize_(payload.data(), payload.size())) {
        error = "The core could not serialize the current game."; return false;
    }
    SaveStateHeader header;
    header.crc1 = game_crc1_;
    header.crc2 = game_crc2_;
    header.payload_size = payload.size();
    const auto directory = save_directory_ / "states";
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec) { error = "Could not create state folder: " + ec.message(); return false; }
    const auto target = directory / ("slot" + std::to_string(std::clamp(slot, 1u, 10u)) + ".s64state");
    auto temporary = target;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) { error = "Could not create the save-state file."; return false; }
        output.write(reinterpret_cast<const char*>(&header), sizeof(header));
        output.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
        output.flush();
        if (!output.good()) { error = "Writing the save-state file failed."; return false; }
    }
    std::filesystem::remove(target, ec);
    ec.clear();
    std::filesystem::rename(temporary, target, ec);
    if (ec) { std::filesystem::remove(temporary); error = "Could not finish saving state: " + ec.message(); return false; }
    error.clear();
    return true;
}
bool N64Core::load_state(unsigned slot, std::string& error) {
    if (!game_loaded_) { error = "Start a game before loading a state."; return false; }
    const auto path = save_directory_ / "states" / ("slot" + std::to_string(std::clamp(slot, 1u, 10u)) + ".s64state");
    std::ifstream input(path, std::ios::binary);
    if (!input) { error = "No saved state exists in slot " + std::to_string(slot) + "."; return false; }
    SaveStateHeader header{};
    input.read(reinterpret_cast<char*>(&header), sizeof(header));
    const char expected[8] = {'S','I','D','D','6','4','S','T'};
    if (!input || std::memcmp(header.magic, expected, 8) != 0 || header.version != 1 ||
        !header.payload_size || header.payload_size > 256u * 1024u * 1024u) {
        error = "The save-state file is damaged or unsupported."; return false;
    }
    if (header.crc1 != game_crc1_ || header.crc2 != game_crc2_) {
        error = "This state belongs to a different cartridge image."; return false;
    }
    std::vector<std::uint8_t> payload(static_cast<std::size_t>(header.payload_size));
    input.read(reinterpret_cast<char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
    if (!input || static_cast<std::size_t>(input.gcount()) != payload.size()) {
        error = "The save-state file is truncated."; return false;
    }
    if (!retro_unserialize_ || !retro_unserialize_(payload.data(), payload.size())) {
        error = "The core rejected this save-state data."; return false;
    }
    error.clear();
    return true;
}
int N64Core::connected_gamepads() const {
    return static_cast<int>(std::count_if(gamepads_.begin(), gamepads_.end(),
        [](SDL_Gamepad* pad) { return pad && SDL_GamepadConnected(pad); }));
}
void N64Core::refresh_gamepads() {
    for (auto*& pad : gamepads_) {
        if (pad && !SDL_GamepadConnected(pad)) { SDL_CloseGamepad(pad); pad = nullptr; }
    }
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (!ids) return;
    for (int i = 0; i < count; ++i) {
        const bool opened = std::any_of(gamepads_.begin(), gamepads_.end(),
            [&](SDL_Gamepad* pad) { return pad && SDL_GetGamepadID(pad) == ids[i]; });
        if (opened) continue;
        const auto free_slot = std::find(gamepads_.begin(), gamepads_.end(), nullptr);
        if (free_slot == gamepads_.end()) break;
        *free_slot = SDL_OpenGamepad(ids[i]);
    }
    SDL_free(ids);
}
bool N64Core::key_down(SDL_Scancode key) const {
    const bool* keys = SDL_GetKeyboardState(nullptr);
    return keys && keys[key];
}
int16_t N64Core::keyboard_axis(SDL_Scancode negative, SDL_Scancode positive) const {
    const bool minus = key_down(negative);
    const bool plus = key_down(positive);
    if (minus == plus) return 0;
    return minus ? static_cast<int16_t>(-32767) : static_cast<int16_t>(32767);
}

bool RETRO_CALLCONV N64Core::environment(unsigned command, void* data) {
    auto* self = active_;
    if (!self) return false;
    switch (command) {
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            if (!data) return false;
            *static_cast<const char**>(data) = self->system_directory_utf8_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            if (!data) return false;
            *static_cast<const char**>(data) = self->save_directory_utf8_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY:
            if (!data) return false;
            *static_cast<const char**>(data) = self->system_directory_utf8_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_LIBRETRO_PATH:
            if (!data) return false;
            *static_cast<const char**>(data) = self->core_path_utf8_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            if (!data) return false;
            *static_cast<bool*>(data) = true;
            return true;
        case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
            if (!data) return false;
            *static_cast<bool*>(data) = true;
            return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            if (!data) return false;
            *static_cast<bool*>(data) = self->core_options_dirty_;
            self->core_options_dirty_ = false;
            return true;
        case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
            if (!data) return false;
            *static_cast<unsigned*>(data) = 0;
            return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            if (!data) return false;
            auto* variable = static_cast<retro_variable*>(data);
            const auto found = variable->key ? self->core_options_.find(variable->key) : self->core_options_.end();
            variable->value = found == self->core_options_.end() ? nullptr : found->second.c_str();
            return true;
        }
        case RETRO_ENVIRONMENT_SET_VARIABLES: {
            if (!data) return false;
            const auto* variables = static_cast<const retro_variable*>(data);
            self->core_options_list_.clear();
            self->core_options_.clear();
            for (std::size_t i = 0; variables[i].key && variables[i].value && i < 512; ++i) {
                auto option = parse_option(variables[i]);
                if (option.key.empty() || option.values.empty()) continue;
                self->core_options_[option.key] = option.value;
                self->core_options_list_.push_back(std::move(option));
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
            if (!data) return false;
            self->pixel_format_ok_ =
                *static_cast<const retro_pixel_format*>(data) == RETRO_PIXEL_FORMAT_XRGB8888;
            return self->pixel_format_ok_;
        case RETRO_ENVIRONMENT_SET_HW_RENDER: {
            if (!data) return false;
            auto* hw = static_cast<retro_hw_render_callback*>(data);
            if (hw->context_type != RETRO_HW_CONTEXT_OPENGL_CORE)
                return false;
            hw->get_current_framebuffer = &N64Core::current_framebuffer;
            hw->get_proc_address = &N64Core::get_proc_address;
            hw->depth = true;
            hw->stencil = true;
            hw->bottom_left_origin = true;
            hw->version_major = 3;
            hw->version_minor = 3;
            hw->cache_context = true;
            self->hw_render_ = *hw;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
            if (!data) return false;
            static_cast<retro_log_callback*>(data)->log = &N64Core::log_printf;
            return true;
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
        case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        case RETRO_ENVIRONMENT_SET_MESSAGE:
        case RETRO_ENVIRONMENT_SET_GEOMETRY:
        case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
            return true;
        case RETRO_ENVIRONMENT_SHUTDOWN:
            self->stop_game();
            return true;
        default:
            return false;
    }
}

void RETRO_CALLCONV N64Core::video_refresh(const void* data, unsigned, unsigned, size_t) {
    if (data && data != RETRO_HW_FRAME_BUFFER_VALID && active_ && !active_->software_video_warning_) {
        active_->software_video_warning_ = true;
        logger().warning("The selected N64 core renderer returned a software frame; this build is configured for the OpenGL hardware renderer.");
    }
}
void RETRO_CALLCONV N64Core::audio_sample(int16_t left, int16_t right) {
    const int16_t samples[2] = {left, right};
    if (active_ && active_->audio_stream_)
        SDL_PutAudioStreamData(active_->audio_stream_, samples, static_cast<int>(sizeof(samples)));
}
size_t RETRO_CALLCONV N64Core::audio_sample_batch(const int16_t* data, size_t frames) {
    if (active_ && active_->audio_stream_ && data && frames)
        SDL_PutAudioStreamData(active_->audio_stream_, data,
            static_cast<int>(std::min<std::size_t>(frames, 32768) * 2 * sizeof(int16_t)));
    return frames;
}
void RETRO_CALLCONV N64Core::input_poll() {}
int16_t RETRO_CALLCONV N64Core::input_state(unsigned port, unsigned device,
                                             unsigned index, unsigned id) {
    auto* self = active_;
    if (!self || port >= self->gamepads_.size()) return 0;
    SDL_Gamepad* pad = self->gamepads_[port];
    const bool keyboard = port == 0 && !pad;
    const auto pressed = [pad, keyboard, self](SDL_GamepadButton button, SDL_Scancode key) -> int16_t {
        return (pad && SDL_GetGamepadButton(pad, button)) || (keyboard && self->key_down(key));
    };
    if (device == RETRO_DEVICE_JOYPAD) {
        switch (id) {
            case RETRO_DEVICE_ID_JOYPAD_B: return pressed(SDL_GAMEPAD_BUTTON_WEST, SDL_SCANCODE_Z);
            case RETRO_DEVICE_ID_JOYPAD_Y: return pressed(SDL_GAMEPAD_BUTTON_NORTH, SDL_SCANCODE_X);
            case RETRO_DEVICE_ID_JOYPAD_SELECT: return pressed(SDL_GAMEPAD_BUTTON_BACK, SDL_SCANCODE_RSHIFT);
            case RETRO_DEVICE_ID_JOYPAD_START: return pressed(SDL_GAMEPAD_BUTTON_START, SDL_SCANCODE_RETURN);
            case RETRO_DEVICE_ID_JOYPAD_UP: return pressed(SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_SCANCODE_UP);
            case RETRO_DEVICE_ID_JOYPAD_DOWN: return pressed(SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_SCANCODE_DOWN);
            case RETRO_DEVICE_ID_JOYPAD_LEFT: return pressed(SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_SCANCODE_LEFT);
            case RETRO_DEVICE_ID_JOYPAD_RIGHT: return pressed(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_SCANCODE_RIGHT);
            case RETRO_DEVICE_ID_JOYPAD_A: return pressed(SDL_GAMEPAD_BUTTON_SOUTH, SDL_SCANCODE_C);
            case RETRO_DEVICE_ID_JOYPAD_X: return pressed(SDL_GAMEPAD_BUTTON_EAST, SDL_SCANCODE_V);
            case RETRO_DEVICE_ID_JOYPAD_L: return pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_SCANCODE_Q);
            case RETRO_DEVICE_ID_JOYPAD_R: return pressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_SCANCODE_E);
            case RETRO_DEVICE_ID_JOYPAD_L2:
                return (pad && SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 12000) || (keyboard && self->key_down(SDL_SCANCODE_1));
            case RETRO_DEVICE_ID_JOYPAD_R2:
                return (pad && SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 12000) || (keyboard && self->key_down(SDL_SCANCODE_3));
            default: return 0;
        }
    }
    if (device == RETRO_DEVICE_ANALOG) {
        if (pad) {
            if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT) {
                if (id == RETRO_DEVICE_ID_ANALOG_X) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
                if (id == RETRO_DEVICE_ID_ANALOG_Y) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            }
            if (index == RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
                if (id == RETRO_DEVICE_ID_ANALOG_X) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX);
                if (id == RETRO_DEVICE_ID_ANALOG_Y) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY);
            }
        } else if (keyboard) {
            if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT) {
                if (id == RETRO_DEVICE_ID_ANALOG_X) return self->keyboard_axis(SDL_SCANCODE_A, SDL_SCANCODE_D);
                if (id == RETRO_DEVICE_ID_ANALOG_Y) return self->keyboard_axis(SDL_SCANCODE_W, SDL_SCANCODE_S);
            }
            if (index == RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
                if (id == RETRO_DEVICE_ID_ANALOG_X) return self->keyboard_axis(SDL_SCANCODE_J, SDL_SCANCODE_L);
                if (id == RETRO_DEVICE_ID_ANALOG_Y) return self->keyboard_axis(SDL_SCANCODE_I, SDL_SCANCODE_K);
            }
        }
    }
    return 0;
}
uintptr_t RETRO_CALLCONV N64Core::current_framebuffer() { return 0; }
retro_proc_address_t RETRO_CALLCONV N64Core::get_proc_address(const char* name) {
    return reinterpret_cast<retro_proc_address_t>(SDL_GL_GetProcAddress(name));
}
void RETRO_CALLCONV N64Core::log_printf(enum retro_log_level level, const char* format, ...) {
    if (!format) return;
    char buffer[2048]{};
    va_list args;
    va_start(args, format);
    vsnprintf_s(buffer, sizeof(buffer), _TRUNCATE, format, args);
    va_end(args);
    if (active_ && level >= RETRO_LOG_WARN) active_->last_core_message_ = buffer;
    if (level >= RETRO_LOG_ERROR) logger().error(buffer);
    else if (level >= RETRO_LOG_WARN) logger().warning(buffer);
    else logger().info(buffer);
}
} // namespace sidd64
