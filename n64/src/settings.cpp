#include "settings.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <windows.h>
namespace sidd64 {
namespace {
std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}
std::wstring module_path() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) return {};
    buffer.resize(length);
    return buffer;
}
std::filesystem::path path_from_utf8(const std::string& value) {
    const auto* first = reinterpret_cast<const char8_t*>(value.data());
    return std::filesystem::path(std::u8string(first, first + value.size()));
}
std::string path_to_utf8(const std::filesystem::path& value) {
    const auto encoded = value.u8string();
    return std::string(reinterpret_cast<const char*>(encoded.data()), encoded.size());
}
} // namespace
bool Settings::load(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) return false;
    std::string line;
    while (std::getline(input, line)) {
        line = trim(std::move(line));
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        const auto split = line.find('=');
        if (split == std::string::npos) continue;
        const auto key = trim(line.substr(0, split));
        const auto value = trim(line.substr(split + 1));
        if (key == "output_renderer") output_renderer = value;
        else if (key == "vsync") vsync = (value == "true" || value == "1");
        else if (key == "low_power_mode") low_power_mode = (value == "true" || value == "1");
        else if (key == "show_performance") show_performance = (value == "true" || value == "1");
        else if (key == "confirm_exit") confirm_exit = (value == "true" || value == "1");
        else if (key == "ui_scale_percent") {
            try { ui_scale_percent = std::clamp(std::stoi(value), 75, 150); }
            catch (...) { ui_scale_percent = 100; }
        } else if (key == "audio_volume_percent") {
            try { audio_volume_percent = std::clamp(std::stoi(value), 0, 150); }
            catch (...) { audio_volume_percent = 80; }
        } else if (key == "window_width") {
            try { window_width = std::clamp(std::stoi(value), 800, 1600); }
            catch (...) { window_width = 1152; }
        } else if (key == "window_height") {
            try { window_height = std::clamp(std::stoi(value), 520, 1000); }
            catch (...) { window_height = 700; }
        } else if (key.rfind("core_option.", 0) == 0) {
            core_options[key.substr(12)] = value;
        } else if (key == "last_rom") last_rom = path_from_utf8(value);
    }
    return true;
}
bool Settings::save(const std::filesystem::path& path) const {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
    std::ofstream output(path, std::ios::trunc);
    if (!output) return false;
    output << "[SIDD64]\n"
           << "output_renderer=" << output_renderer << '\n'
           << "vsync=" << (vsync ? "true" : "false") << '\n'
           << "low_power_mode=" << (low_power_mode ? "true" : "false") << '\n'
           << "show_performance=" << (show_performance ? "true" : "false") << '\n'
           << "confirm_exit=" << (confirm_exit ? "true" : "false") << '\n'
           << "ui_scale_percent=" << ui_scale_percent << '\n'
           << "audio_volume_percent=" << audio_volume_percent << '\n'
           << "window_width=" << window_width << '\n'
           << "window_height=" << window_height << '\n'
           << "last_rom=" << path_to_utf8(last_rom) << '\n';
    for (const auto& [key, value] : core_options)
        output << "core_option." << key << '=' << value << '\n';
    return output.good();
}
std::filesystem::path executable_directory() {
    const auto path = module_path();
    return path.empty() ? std::filesystem::current_path() : std::filesystem::path(path).parent_path();
}
std::filesystem::path data_directory() {
    const auto exe_dir = executable_directory();
    if (std::filesystem::exists(exe_dir / "portable.flag")) return exe_dir / "PortableData";
    wchar_t* local_app_data = nullptr;
    size_t length = 0;
    if (_wdupenv_s(&local_app_data, &length, L"LOCALAPPDATA") == 0 && local_app_data != nullptr) {
        std::filesystem::path root(local_app_data);
        free(local_app_data);
        return root / L"SIDD64";
    }
    return exe_dir / "UserData";
}
} // namespace sidd64
