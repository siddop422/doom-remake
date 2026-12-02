#pragma once
#include "rom_file.hpp"
#include "settings.hpp"
#include <SDL3/SDL.h>
#include <filesystem>
#include <string>
#include <vector>
namespace sidd64 {
class App {
public:
    App(SDL_Window* window, SDL_Renderer* renderer, Settings& settings,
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
    void open_rom_dialog();
    void save_settings();
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    Settings& settings_;
    std::filesystem::path settings_path_;
    Page page_ = Page::Home;
    std::vector<RomInfo> library_;
    std::string notice_ = "Frontend initialized. The N64 core has not been connected yet.";
    std::string last_error_;
};
} // namespace sidd64
