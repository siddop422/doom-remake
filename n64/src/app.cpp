#include "app.hpp"
#include "logger.hpp"
#include "n64_core.hpp"
#include <algorithm>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <imgui.h>
namespace sidd64 {
namespace {
std::string hex32(std::uint32_t value) {
    std::ostringstream out;
    out << "0x" << std::uppercase << std::hex << std::setw(8) << std::setfill('0') << value;
    return out.str();
}
void section_title(const char* title, const char* subtitle) {
    ImGui::TextUnformatted(title);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.62f, 0.70f, 1.0f));
    ImGui::TextWrapped("%s", subtitle);
    ImGui::PopStyleColor();
    ImGui::Spacing();
}
void unavailable_feature(const char* name, const char* detail) {
    ImGui::BeginDisabled();
    ImGui::Button(name, ImVec2(170, 30));
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", detail);
}
} // namespace

App::App(SDL_Window* window, Settings& settings, N64Core& core,
         std::filesystem::path settings_path)
    : window_(window), core_(core), settings_(settings), settings_path_(std::move(settings_path)) {}

void App::save_settings() {
    if (settings_.save(settings_path_)) {
        notice_ = "Settings saved.";
        logger().info("Settings saved.");
    } else {
        last_error_ = "Could not save settings to " + settings_path_.string();
        logger().error(last_error_);
    }
}

void App::open_rom_dialog() {
    wchar_t file_name[32768]{};
    const wchar_t filter[] =
        L"Nintendo 64 images (*.z64;*.v64;*.n64;*.r64;*.rom;*.ndd;*.bin;*.u1)\0*.z64;*.v64;*.n64;*.r64;*.rom;*.ndd;*.bin;*.u1\0All files (*.*)\0*.*\0"
        L"All files (*.*)\0*.*\0\0";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = file_name;
    dialog.nMaxFile = static_cast<DWORD>(std::size(file_name));
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    dialog.lpstrTitle = L"Open a legally obtained Nintendo 64 image";
    if (!GetOpenFileNameW(&dialog)) return;

    const std::filesystem::path path(file_name);
    auto loaded = load_n64_image(path);
    if (!loaded.ok) {
        last_error_ = loaded.error;
        notice_ = "Image rejected.";
        logger().warning("Image rejected: " + path.string() + " - " + loaded.error);
        return;
    }
    library_.erase(std::remove_if(library_.begin(), library_.end(),
        [&](const RomInfo& item) { return item.path == loaded.info.path; }), library_.end());
    library_.insert(library_.begin(), loaded.info);
    selected_rom_ = path;
    settings_.last_rom = path;
    save_settings();
    if (loaded.info.is_64dd_disk) {
        notice_ = "64DD disk image loaded into the library. A user-supplied 64DD IPL may be required to boot it.";
        logger().info("64DD disk image recognized: " + path.string());
    } else {
        notice_ = "N64 cartridge validated. Press Play selected to start emulation.";
        logger().info("N64 image validated: " + loaded.info.title + " (" + loaded.info.byte_order + ")");
    }
    last_error_.clear();
}

void App::draw_sidebar() {
    ImGui::BeginChild("sidebar", ImVec2(204, 0), true);
    ImGui::Spacing();
    ImGui::Indent(12);
    ImGui::TextColored(ImVec4(0.35f, 0.80f, 0.98f, 1.0f), "SIDD64");
    ImGui::TextDisabled("NINTENDO 64  |  WINDOWS");
    ImGui::Unindent(12);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const auto nav = [&](const char* label, Page page) {
        if (ImGui::Selectable(label, page_ == page, 0, ImVec2(0, 36))) page_ = page;
    };
    nav("  Overview", Page::Home);
    nav("  Game library", Page::Library);
    nav("  Graphics", Page::Graphics);
    nav("  Audio", Page::Audio);
    nav("  Controllers", Page::Controllers);
    nav("  Saves & states", Page::Saves);
    nav("  Tools & debugger", Page::Tools);
    nav("  Logs & diagnostics", Page::Logs);
    nav("  About", Page::About);
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 78);
    ImGui::Separator();
    ImGui::TextDisabled("BUILD 0.2.0  |  N64 CORE");
    ImGui::TextDisabled("No game files included");
    ImGui::EndChild();
}

void App::draw_home() {
    section_title("Overview", "Your games, emulation core and local saves in one place.");
    ImGui::BeginChild("hero", ImVec2(0, 144), true);
    ImGui::TextColored(ImVec4(0.35f, 0.80f, 0.98f, 1.0f), "SIDD64");
    ImGui::SameLine();
    ImGui::TextDisabled("DEVELOPMENT BUILD");
    ImGui::Spacing();
    ImGui::Text("Native Windows N64 emulator");
    ImGui::TextWrapped("Mupen64Plus-Next is loaded as a local Libretro core. Cartridge emulation, OpenGL video, audio and keyboard input run inside SIDD64; no network connection is used during play.");
    ImGui::Spacing();
    if (ImGui::Button("Open N64 image", ImVec2(160, 34))) open_rom_dialog();
    ImGui::SameLine();
    ImGui::BeginDisabled(selected_rom_.empty() || !core_.available());
    if (ImGui::Button("Play selected", ImVec2(140, 34))) play_selected();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("View core info", ImVec2(140, 34))) page_ = Page::About;
    ImGui::EndChild();

    ImGui::Spacing();
    ImGui::Columns(3, "overview_stats", false);
    ImGui::BeginChild("stat_roms", ImVec2(0, 76), true);
    ImGui::TextDisabled("LIBRARY ITEMS"); ImGui::Text("%zu", library_.size());
    ImGui::EndChild();
    ImGui::NextColumn();
    ImGui::BeginChild("stat_frontend", ImVec2(0, 76), true);
    ImGui::TextDisabled("CORE"); ImGui::Text(core_.available() ? "Mupen64Plus-Next" : "Missing DLL");
    ImGui::EndChild();
    ImGui::NextColumn();
    ImGui::BeginChild("stat_core", ImVec2(0, 76), true);
    ImGui::TextDisabled("EMULATION");
    ImGui::TextColored(core_.available() ? ImVec4(0.34f, 0.83f, 0.58f, 1.0f) : ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
                       core_.available() ? "Ready" : "Core missing");
    ImGui::EndChild();
    ImGui::Columns(1);
    ImGui::Spacing();
    ImGui::Text("Recent activity");
    ImGui::BeginChild("recent_activity", ImVec2(0, 110), true);
    ImGui::TextWrapped("%s", notice_.c_str());
    if (!last_error_.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%s", last_error_.c_str());
    }
    ImGui::EndChild();
}

void App::draw_library() {
    section_title("Game library", "Launch your own N64 cartridge dumps and 64DD disk images. No ROMs or firmware are bundled.");
    if (ImGui::Button("Add image", ImVec2(130, 34))) open_rom_dialog();
    ImGui::SameLine();
    ImGui::BeginDisabled(selected_rom_.empty() || !core_.available());
    if (ImGui::Button("Play selected", ImVec2(140, 34))) play_selected();
    ImGui::EndDisabled();
    ImGui::Spacing();
    if (library_.empty()) {
        ImGui::BeginChild("empty_library", ImVec2(0, 150), true);
        ImGui::Text("Your library is empty.");
        ImGui::TextDisabled("Supported cartridge formats: .z64, .v64, .n64, .bin, .u1 and .rom. 64DD disk images: .ndd.");
        ImGui::EndChild();
        return;
    }
    if (ImGui::BeginTable("library_table", 5, ImGuiTableFlags_BordersInnerV |
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
                          ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Region", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 90.0f);
        ImGui::TableSetupColumn("Format", ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableSetupColumn("CRC1 / CRC2", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableHeadersRow();
        for (const auto& item : library_) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (ImGui::Selectable(item.title.c_str(), selected_rom_ == item.path,
                                  ImGuiSelectableFlags_SpanAllColumns))
                selected_rom_ = item.path;
            ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(item.region.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::TextUnformatted(format_bytes(item.file_size).c_str());
            ImGui::TableSetColumnIndex(3); ImGui::TextUnformatted(item.byte_order.c_str());
            ImGui::TableSetColumnIndex(4); ImGui::Text("%s / %s", hex32(item.crc1).c_str(), hex32(item.crc2).c_str());
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::TextDisabled("Select a title, then press Play selected. All emulation and save data stays on this PC.");
}

void App::draw_graphics() {
    section_title("Graphics", "The bundled Mupen64Plus-Next core currently uses its OpenGL hardware-rendering path.");
    ImGui::Text("Active core renderer");
    ImGui::TextColored(ImVec4(0.35f, 0.80f, 0.98f, 1.0f), "OpenGL 3.3 Core / GLideN64");
    ImGui::TextDisabled("The core also includes Angrylion and ParaLLEl-RDP components; alternate renderer switching is not exposed in this first integration.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Display");
    ImGui::TextDisabled("VSync controls the host OpenGL swap interval. It does not change N64 hardware timing.");
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::Checkbox("VSync", &settings_.vsync);
    ImGui::Checkbox("Show performance overlay", &settings_.show_performance);
    ImGui::Checkbox("Low-power UI mode", &settings_.low_power_mode);
    if (ImGui::Button("Save graphics settings")) save_settings();
}

void App::draw_audio() {
    section_title("Audio", "N64 audio samples are sent to the selected Windows playback device through an SDL audio stream.");
    ImGui::Text("Audio output: default Windows playback device");
    ImGui::TextDisabled("The core reports its native sample rate. SDL converts the stream to the active device format.");
}
void App::draw_controllers() {
    section_title("Controllers", "Keyboard input is connected to Libretro's four N64 controller ports. Gamepad remapping is a follow-up.");
    ImGui::Text("Player 1 keyboard layout");
    ImGui::BulletText("Left stick: W A S D");
    ImGui::BulletText("D-pad: Arrow keys");
    ImGui::BulletText("A / B: C / Z");
    ImGui::BulletText("C-buttons: I J K L");
    ImGui::BulletText("Z trigger: Right Shift");
    ImGui::BulletText("L / R: Q / E");
    ImGui::BulletText("Start: Enter");
    ImGui::TextDisabled("The N64 core exposes four controller ports; this first host mapping currently drives Player 1 from the keyboard.");
}
void App::draw_saves() {
    section_title("Saves & states", "Mupen64Plus-Next writes cartridge save data into the local SIDD64 save folder.");
    ImGui::Text("Local saves folder");
    ImGui::TextWrapped("%s", (data_directory() / "saves").string().c_str());
    ImGui::TextDisabled("The core supports save states, rewind and cheats through Libretro. Dedicated SIDD64 controls and state-slot management are not connected yet.");
    unavailable_feature("Save state manager", "UI integration pending");
    unavailable_feature("Rewind controls", "UI integration pending");
    unavailable_feature("Cheat editor", "UI integration pending");
}
void App::draw_tools() {
    section_title("Tools & debugger", "The N64 execution core is live. Advanced debugger panels will be connected separately.");
    ImGui::Text("Core version: %s", core_.version().c_str());
    ImGui::TextDisabled("No online services or telemetry are used by the bundled core.");
    unavailable_feature("CPU / RSP / RDP debugger", "Dedicated viewer not connected");
    unavailable_feature("Cheat editor", "Libretro cheat API UI pending");
    unavailable_feature("Frame advance and trace", "Debugger UI pending");
}
void App::draw_logs() {
    section_title("Logs & diagnostics", "Local-only diagnostics. No telemetry is uploaded.");
    const auto log_path = logger().path();
    ImGui::Text("Log file");
    ImGui::TextWrapped("%s", log_path.string().c_str());
    ImGui::TextDisabled("Unhandled Windows exceptions write a .dmp file when minidump support is enabled.");
    if (ImGui::Button("Open data folder", ImVec2(150, 32))) {
        const auto folder = log_path.parent_path();
        ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::SameLine();
    if (ImGui::Button("Open log file", ImVec2(150, 32)) && std::filesystem::exists(log_path))
        ShellExecuteW(nullptr, L"open", log_path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (!last_error_.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%s", last_error_.c_str());
    }
}
void App::draw_about() {
    section_title("About SIDD64", "A native Windows N64 emulator with a bundled Libretro-compatible emulation core.");
    ImGui::Text("Project: SIDD64");
    ImGui::Text("Version: 0.2.0 core integration");
    ImGui::Text("Frontend: C++20 + Dear ImGui + SDL3");
    ImGui::Text("Core: %s", core_.version().c_str());
    ImGui::Text("Runtime: core embedded in EXE; offline");
    ImGui::Text("Video: OpenGL 3.3 hardware renderer");
    ImGui::Text("Audio: SDL3 audio stream");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Bundled emulation engine");
    ImGui::BulletText("Mupen64Plus-Next (Libretro API), GPL-2.0 license included with the core package.");
    ImGui::BulletText("N64 CPU, RSP, RDP plugins, timing and audio emulation supplied by the core.");
    ImGui::BulletText("64DD .ndd loading is exposed; a matching user-supplied IPL may be required.");
    ImGui::BulletText("Common cartridge byte orders .z64, .v64 and .n64 are normalized before loading.");
    ImGui::Spacing();
    ImGui::TextWrapped("Games, disks, saves and 64DD IPL firmware are not bundled. The emulator and core are embedded in the standalone executable, so games can be launched offline after the first local extraction.");
    ImGui::Spacing();
    ImGui::TextDisabled("Created by Sidd with AI-assisted development. Not affiliated with Nintendo.");
}

void App::play_selected() {
    if (selected_rom_.empty()) return;
    auto image = load_n64_image(selected_rom_);
    if (!image.ok) {
        last_error_ = image.error;
        return;
    }
    std::string error;
    if (!core_.start_game(image, error)) {
        last_error_ = error;
        notice_ = "Could not start the selected game.";
        return;
    }
    last_error_.clear();
    notice_ = "Now playing: " + core_.game_title();
}

void App::draw_play() {
    ImGui::SetNextWindowPos(ImVec2(18, 18), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.68f);
    const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus;
    ImGui::Begin("SIDD64 in-game controls", nullptr, flags);
    ImGui::TextColored(ImVec4(0.35f, 0.80f, 0.98f, 1.0f), "SIDD64");
    ImGui::SameLine();
    ImGui::TextUnformatted(core_.game_title().c_str());
    ImGui::SameLine();
    if (ImGui::Button("Close game")) {
        core_.stop_game();
        page_ = Page::Home;
    }
    ImGui::TextDisabled("WASD: stick   Arrows: D-pad   Z/X/C: buttons   IJKL: C-buttons   Enter: Start");
    ImGui::End();
}

void App::draw() {
    if (core_.game_loaded()) {
        draw_play();
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("SIDD64 Root", nullptr, flags);
    draw_sidebar();
    ImGui::SameLine();
    ImGui::BeginChild("main_content", ImVec2(0, 0), false);
    ImGui::BeginChild("topbar", ImVec2(0, 46), true);
    ImGui::Text("NINTENDO 64 EMULATOR");
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 166);
    ImGui::TextColored(core_.available() ? ImVec4(0.34f, 0.83f, 0.58f, 1.0f) : ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
                       core_.available() ? "CORE READY" : "CORE MISSING");
    ImGui::EndChild();
    ImGui::Spacing();
    switch (page_) {
        case Page::Home: draw_home(); break;
        case Page::Library: draw_library(); break;
        case Page::Graphics: draw_graphics(); break;
        case Page::Audio: draw_audio(); break;
        case Page::Controllers: draw_controllers(); break;
        case Page::Saves: draw_saves(); break;
        case Page::Tools: draw_tools(); break;
        case Page::Logs: draw_logs(); break;
        case Page::About: draw_about(); break;
    }
    ImGui::EndChild();
    ImGui::End();
}
} // namespace sidd64
