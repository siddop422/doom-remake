#include "n64_core.hpp"
#include "logger.hpp"
#include <SDL3/SDL.h>
#include <filesystem>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: sidd64_core_smoke <temporary-test-data-folder>\n";
        return 2;
    }
    if (!SDL_Init(0)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 3;
    }

    const auto root = std::filesystem::path(argv[1]);
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    ec.clear();
    std::filesystem::create_directories(root, ec);
    sidd64::logger().open(root / "smoke.log");

    int result = 0;
    {
        sidd64::N64Core core;
        std::string error;
        const auto embedded_path = root / "cores" / "mupen64plus_next_libretro.dll";
        if (!core.load(embedded_path, root / "system", root / "saves", error)) {
            std::cerr << "Core load failed: " << error << "\n";
            result = 1;
        } else {
            std::cout << "Loaded core: " << core.version() << "\n";
            if (!core.available()) {
                std::cerr << "Core reported success but is not available.\n";
                result = 1;
            }
        }
    }

    SDL_Quit();
    std::filesystem::remove_all(root, ec);
    return result;
}
