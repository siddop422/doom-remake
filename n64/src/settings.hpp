#pragma once
#include <filesystem>
#include <string>
namespace sidd64 {
struct Settings {
    std::string output_renderer = "auto";
    bool vsync = true;
    bool low_power_mode = false;
    bool show_performance = true;
    bool confirm_exit = true;
    int ui_scale_percent = 100;
    std::filesystem::path last_rom;
    bool load(const std::filesystem::path& path);
    bool save(const std::filesystem::path& path) const;
};
[[nodiscard]] std::filesystem::path executable_directory();
[[nodiscard]] std::filesystem::path data_directory();
} // namespace sidd64
