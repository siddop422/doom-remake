#include "app.hpp"
#include "crash_handler_win.hpp"
#include "logger.hpp"
#include "n64_core.hpp"
#include "settings.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_opengl3.h>
#include <windows.h>
#include <filesystem>
#include <string_view>

namespace {
void apply_style() {
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowRounding = 10.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 7.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.ItemSpacing = ImVec2(10.0f, 9.0f);
    style.WindowPadding = ImVec2(18.0f, 16.0f);
    style.FramePadding = ImVec2(10.0f, 7.0f);
    auto* c = style.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.065f, 0.085f, 1.0f);
    c[ImGuiCol_ChildBg] = ImVec4(0.075f, 0.088f, 0.115f, 1.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.08f, 0.095f, 0.125f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.17f, 0.20f, 0.25f, 0.75f);
    c[ImGuiCol_FrameBg] = ImVec4(0.12f, 0.14f, 0.18f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.17f, 0.22f, 0.29f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.20f, 0.27f, 0.36f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.12f, 0.31f, 0.46f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.16f, 0.42f, 0.60f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.12f, 0.35f, 0.53f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.12f, 0.25f, 0.36f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.16f, 0.34f, 0.48f, 1.0f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.18f, 0.39f, 0.55f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(0.35f, 0.80f, 0.98f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.25f, 0.66f, 0.88f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.35f, 0.80f, 0.98f, 1.0f);
    c[ImGuiCol_Separator] = ImVec4(0.18f, 0.22f, 0.29f, 1.0f);
    c[ImGuiCol_Text] = ImVec4(0.91f, 0.93f, 0.96f, 1.0f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.55f, 0.63f, 1.0f);
}
bool init_opengl() {
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) &&
           SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) &&
           SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24) &&
           SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR command_line, int) {
    using namespace sidd64;
    const auto data_dir = data_directory();
    std::error_code ec;
    std::filesystem::create_directories(data_dir / "logs", ec);
    logger().open(data_dir / "logs" / "sidd64.log");
    install_crash_handler(data_dir / "crash-reports");
    logger().info("Starting SIDD64 0.3.0 with integrated N64 core.");
    logger().info(std::filesystem::exists(executable_directory() / "portable.flag")
        ? "Portable mode enabled." : "Per-user data mode enabled.");

    const std::wstring_view arguments = command_line ? std::wstring_view(command_line) : std::wstring_view{};
    if (arguments.find(L"--self-test") != std::wstring_view::npos) {
        // CI and troubleshooting mode: verify the embedded core can be extracted
        // and initialized without depending on a desktop OpenGL driver or audio device.
        if (!SDL_Init(0)) {
            logger().error(std::string("SDL base initialization failed in self-test: ") + SDL_GetError());
            return 1;
        }
        int result = 0;
        {
            N64Core core;
            std::string core_error;
            auto core_path = executable_directory() / "cores" / "mupen64plus_next_libretro.dll";
            if (!std::filesystem::exists(core_path))
                core_path = data_dir / "cores" / "mupen64plus_next_libretro.dll";
            if (!core.load(core_path, data_dir / "system", data_dir / "saves", core_error)) {
                logger().error("Embedded core self-test failed: " + core_error);
                result = 2;
            } else {
                logger().info("Embedded core self-test passed: " + core.version());
            }
        }
        SDL_Quit();
        return result;
    }

    Settings settings;
    const auto settings_path = data_dir / "settings.ini";
    settings.load(settings_path);

    SDL_SetAppMetadata("SIDD64", "0.3.0", "com.sidd.sidd64");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        logger().error(std::string("SDL video initialization failed: ") + SDL_GetError());
        MessageBoxA(nullptr, SDL_GetError(), "SIDD64 startup error", MB_ICONERROR | MB_OK);
        return 1;
    }
    // Audio and gamepad devices are optional. A missing/headless audio endpoint
    // must not prevent the video frontend from starting or ROMs from booting.
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        logger().warning(std::string("Audio subsystem unavailable; games will run muted: ") + SDL_GetError());
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        logger().warning(std::string("Gamepad subsystem unavailable; keyboard input remains available: ") + SDL_GetError());
    if (!init_opengl()) {
        logger().error(std::string("OpenGL attribute setup failed: ") + SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "SIDD64 — Nintendo 64 Emulator", settings.window_width, settings.window_height,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_OPENGL);
    if (!window) {
        logger().error(std::string("Window creation failed: ") + SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 800, 520);

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    if (!gl_context || !SDL_GL_MakeCurrent(window, gl_context)) {
        logger().error(std::string("OpenGL context creation failed: ") + SDL_GetError());
        if (gl_context) SDL_GL_DestroyContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(settings.vsync ? 1 : 0);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    apply_style();
    if (!ImGui_ImplSDL3_InitForOpenGL(window, gl_context) ||
        !ImGui_ImplOpenGL3_Init("#version 330 core")) {
        logger().error("Dear ImGui SDL3/OpenGL backend initialization failed.");
        ImGui::DestroyContext();
        SDL_GL_DestroyContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    {
        N64Core core;
        std::string core_error;
        auto core_path = executable_directory() / "cores" / "mupen64plus_next_libretro.dll";
        if (!std::filesystem::exists(core_path))
            core_path = data_dir / "cores" / "mupen64plus_next_libretro.dll";
        if (!core.load(core_path, data_dir / "system", data_dir / "saves", core_error))
            logger().error("N64 core unavailable: " + core_error);

        App app(window, settings, core, settings_path);
        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    running = false;
            }

            if (core.game_loaded()) {
                core.run_frame();
            } else {
                int drawable_w = 0;
                int drawable_h = 0;
                SDL_GetWindowSizeInPixels(window, &drawable_w, &drawable_h);
                glViewport(0, 0, drawable_w, drawable_h);
                glClearColor(0.055f, 0.065f, 0.085f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            }

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            app.draw();
            ImGui::Render();

            int drawable_w = 0;
            int drawable_h = 0;
            SDL_GetWindowSizeInPixels(window, &drawable_w, &drawable_h);
            glViewport(0, 0, drawable_w, drawable_h);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            SDL_GL_SwapWindow(window);
        }
        settings.save(settings_path);
        core.stop_game();
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    logger().info("SIDD64 exited normally.");
    return 0;
}
