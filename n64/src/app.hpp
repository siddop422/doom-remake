#pragma once
#include "rom_file.hpp"
#include "settings.hpp"
#include "n64_core.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <string>
#include <vector>
namespace sidd64 {
class App {
public:
    App(SDL_Window* window, Settings& settings, N64Core& core,
        std::filesystem::path settings_path);
    void draw();
private:
    enum class Page { Home, Library, Graphics, Audio, Controllers, Saves, Tools, Logs, About };
    void draw_sidebar();
    void draw_home();
    void draw_library();
    void draw_graphics();
    void draw_audio();
    void draw_controllers();
    void draw_saves();
    void draw_tools();
    void draw_logs();
    void draw_about();
    void draw_play();
    void play_selected();
    void open_rom_dialog();
    void save_settings();
    SDL_Window* window_ = nullptr;
    N64Core& core_;
    Settings& settings_;
    std::filesystem::path settings_path_;
    Page page_ = Page::Home;
    std::vector<RomInfo> library_;
    std::filesystem::path selected_rom_;
    std::string notice_ = "SIDD64 is ready. Select a cartridge image and press Play.";
    std::string last_error_;
    std::string state_message_;
    int state_slot_ = 1;
    std::array<char, 512> cheat_code_{};
};
} // namespace sidd64
