#pragma once
#include <filesystem>
#include <string>
#include <unordered_map>
namespace sidd64 {
struct Settings {
    std::string output_renderer = "auto";
    bool vsync = true;
    bool low_power_mode = false;
    bool show_performance = true;
    bool confirm_exit = true;
    int ui_scale_percent = 100;
    int audio_volume_percent = 80;
    int window_width = 1152;
    int window_height = 700;
    std::unordered_map<std::string, std::string> core_options;
    std::filesystem::path last_rom;
    bool load(const std::filesystem::path& path);
    bool save(const std::filesystem::path& path) const;
};
[[nodiscard]] std::filesystem::path executable_directory();
[[nodiscard]] std::filesystem::path data_directory();
} // namespace sidd64
