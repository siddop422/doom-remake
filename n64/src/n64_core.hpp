#pragma once
#include "rom_file.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <libretro.h>

namespace sidd64 {
struct CoreOption {
    std::string key;
    std::string description;
    std::vector<std::string> values;
    std::string value;
};
class N64Core {
public:
    N64Core() = default;
    ~N64Core();
    N64Core(const N64Core&) = delete;
    N64Core& operator=(const N64Core&) = delete;

    bool load(const std::filesystem::path& core_dll,
              const std::filesystem::path& system_directory,
              const std::filesystem::path& save_directory,
              std::string& error);
    bool start_game(const RomLoadResult& image, std::string& error);
    void stop_game();
    void run_frame();
    void reset_game();
    bool save_state(unsigned slot, std::string& error) const;
    bool load_state(unsigned slot, std::string& error);
    bool set_core_option(const std::string& key, const std::string& value);
    void set_audio_gain(float gain);
    void set_cheat(unsigned index, bool enabled, const std::string& code);
    void clear_cheats();
    [[nodiscard]] bool has_64dd_firmware() const;
    [[nodiscard]] std::filesystem::path firmware_path() const;
    [[nodiscard]] const std::vector<CoreOption>& core_options() const { return core_options_list_; }
    [[nodiscard]] int connected_gamepads() const;
    [[nodiscard]] double frame_time_ms() const { return frame_time_ms_; }
    [[nodiscard]] bool available() const { return module_ != nullptr && initialized_; }
    [[nodiscard]] bool game_loaded() const { return game_loaded_; }
    [[nodiscard]] const std::string& version() const { return version_; }
    [[nodiscard]] const std::string& game_title() const { return game_title_; }
    [[nodiscard]] double fps() const { return fps_; }

private:
    static N64Core* active_;
    static bool RETRO_CALLCONV environment(unsigned command, void* data);
    static void RETRO_CALLCONV video_refresh(const void* data, unsigned width,
                                              unsigned height, size_t pitch);
    static void RETRO_CALLCONV audio_sample(int16_t left, int16_t right);
    static size_t RETRO_CALLCONV audio_sample_batch(const int16_t* data, size_t frames);
    static void RETRO_CALLCONV input_poll();
    static int16_t RETRO_CALLCONV input_state(unsigned port, unsigned device,
                                               unsigned index, unsigned id);
    static uintptr_t RETRO_CALLCONV current_framebuffer();
    static retro_proc_address_t RETRO_CALLCONV get_proc_address(const char* name);
    static void RETRO_CALLCONV log_printf(enum retro_log_level level, const char* format, ...);

    bool resolve_api(std::string& error);
    void close_audio();
    bool key_down(SDL_Scancode key) const;
    int16_t keyboard_axis(SDL_Scancode negative, SDL_Scancode positive) const;
    void refresh_gamepads();

    HMODULE module_ = nullptr;
    bool initialized_ = false;
    bool game_loaded_ = false;
    bool hw_context_ready_ = false;
    bool software_video_warning_ = false;
    bool pixel_format_ok_ = true;
    bool core_options_dirty_ = false;
    std::filesystem::path system_directory_;
    std::filesystem::path save_directory_;
    std::string last_core_message_;
    std::vector<CoreOption> core_options_list_;
    std::array<SDL_Gamepad*, 4> gamepads_{};
    std::chrono::steady_clock::time_point fps_window_start_{};
    std::uint64_t frames_in_window_ = 0;
    double frame_time_ms_ = 0.0;
    std::uint32_t game_crc1_ = 0;
    std::uint32_t game_crc2_ = 0;
    float audio_gain_ = 0.80f;
    retro_hw_render_callback hw_render_{};
    retro_system_av_info av_info_{};
    SDL_AudioStream* audio_stream_ = nullptr;
    std::shared_ptr<std::vector<std::uint8_t>> game_bytes_;
    std::string core_path_utf8_;
    std::string system_directory_utf8_;
    std::string save_directory_utf8_;
    std::string game_path_utf8_;
    std::string game_title_;
    std::string version_ = "not loaded";
    double fps_ = 60.0;
    std::unordered_map<std::string, std::string> core_options_;

#define SIDD64_RETRO_FN(name) decltype(&name) name##_ = nullptr
    SIDD64_RETRO_FN(retro_api_version);
    SIDD64_RETRO_FN(retro_set_environment);
    SIDD64_RETRO_FN(retro_set_video_refresh);
    SIDD64_RETRO_FN(retro_set_audio_sample);
    SIDD64_RETRO_FN(retro_set_audio_sample_batch);
    SIDD64_RETRO_FN(retro_set_input_poll);
    SIDD64_RETRO_FN(retro_set_input_state);
    SIDD64_RETRO_FN(retro_init);
    SIDD64_RETRO_FN(retro_deinit);
    SIDD64_RETRO_FN(retro_get_system_info);
    SIDD64_RETRO_FN(retro_get_system_av_info);
    SIDD64_RETRO_FN(retro_load_game);
    SIDD64_RETRO_FN(retro_unload_game);
    SIDD64_RETRO_FN(retro_run);
    SIDD64_RETRO_FN(retro_reset);
    SIDD64_RETRO_FN(retro_set_controller_port_device);
    SIDD64_RETRO_FN(retro_serialize_size);
    SIDD64_RETRO_FN(retro_serialize);
    SIDD64_RETRO_FN(retro_unserialize);
    SIDD64_RETRO_FN(retro_cheat_reset);
    SIDD64_RETRO_FN(retro_cheat_set);
#undef SIDD64_RETRO_FN
};
} // namespace sidd64
