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
#include <fstream>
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
    : window_(window), core_(core), settings_(settings), settings_path_(std::move(settings_path)) {
    core_.set_audio_gain(static_cast<float>(settings_.audio_volume_percent) / 100.0f);
    for (const auto& [key, value] : settings_.core_options)
        core_.set_core_option(key, value);
}

void App::save_settings() {
    for (const auto& option : core_.core_options())
        settings_.core_options[option.key] = option.value;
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
    ImGui::Text("64DD firmware");
    ImGui::SameLine();
    ImGui::TextColored(core_.has_64dd_firmware() ? ImVec4(0.34f, 0.83f, 0.58f, 1.0f) : ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
        "%s", core_.has_64dd_firmware() ? "IPL.n64 found" : "Optional — not installed");
    ImGui::TextDisabled("Only .ndd disk images need a matching user-supplied IPL. Cartridge ROMs do not.");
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
    ImGui::TextDisabled("64DD IPL status:");
    ImGui::SameLine();
    ImGui::TextColored(core_.has_64dd_firmware() ? ImVec4(0.34f, 0.83f, 0.58f, 1.0f) : ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
        "%s", core_.has_64dd_firmware() ? "Found" : "Not installed (optional)");
    if (ImGui::Button("Open firmware folder", ImVec2(175, 30))) {
        std::error_code ec;
        std::filesystem::create_directories(core_.firmware_path().parent_path(), ec);
        ShellExecuteW(nullptr, L"open", core_.firmware_path().parent_path().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Needed for .ndd only");
    ImGui::Spacing();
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
    section_title("Graphics", "The current host renderer is OpenGL 3.3 / GLideN64. Unsupported renderer switches are not shown.");
    ImGui::Text("Active host renderer: OpenGL 3.3 Core");
    ImGui::TextDisabled("Other RDP rendering paths are not connected to this host build.");
    ImGui::Separator();
    static const char* sizes[] = {"960 x 600", "1024 x 640", "1152 x 700", "1200 x 720", "1280 x 720", "1366 x 768"};
    static const int widths[] = {960, 1024, 1152, 1200, 1280, 1366};
    static const int heights[] = {600, 640, 700, 720, 720, 768};
    int selected = 2;
    for (int i = 0; i < 6; ++i)
        if (settings_.window_width == widths[i] && settings_.window_height == heights[i]) selected = i;
    if (ImGui::Combo("Window size", &selected, sizes, IM_ARRAYSIZE(sizes))) {
        settings_.window_width = widths[selected];
        settings_.window_height = heights[selected];
        SDL_SetWindowSize(window_, widths[selected], heights[selected]);
    }
    ImGui::Checkbox("VSync", &settings_.vsync);
    SDL_GL_SetSwapInterval(settings_.vsync ? 1 : 0);
    ImGui::Checkbox("Show performance overlay", &settings_.show_performance);
    ImGui::Checkbox("Low-power idle mode", &settings_.low_power_mode);
    if (ImGui::Button("Save graphics settings")) save_settings();
}

void App::draw_audio() {
    section_title("Audio", "Audio is sent to the current Windows default playback device. Volume is applied to the SDL output stream.");
    ImGui::Text("Output device: Windows default playback device");
    ImGui::TextDisabled("Output-device selection and latency controls are not exposed yet.");
    int volume = settings_.audio_volume_percent;
    if (ImGui::SliderInt("Volume", &volume, 0, 150, "%d%%")) {
        settings_.audio_volume_percent = volume;
        core_.set_audio_gain(static_cast<float>(volume) / 100.0f);
    }
    if (ImGui::Button("Save audio settings")) save_settings();
}
void App::draw_controllers() {
    section_title("Controllers", "Four N64 controller ports are exposed. SDL gamepads are detected and assigned in connection order.");
    ImGui::Text("Connected gamepads: %d / 4", core_.connected_gamepads());
    ImGui::Separator();
    ImGui::Text("Player 1 keyboard fallback");
    ImGui::BulletText("Analog stick: W A S D");
    ImGui::BulletText("D-pad: Arrow keys");
    ImGui::BulletText("A / B: C / Z");
    ImGui::BulletText("C-button directions: I J K L");
    ImGui::BulletText("Z trigger: Right Shift");
    ImGui::BulletText("L / R: Q / E");
    ImGui::BulletText("Start: Enter");
    ImGui::Separator();
    ImGui::TextDisabled("Players 2–4 require SDL-compatible gamepads. Custom remapping and saved controller profiles are not implemented yet.");
}
void App::draw_saves() {
    section_title("Saves & states", "Cartridge saves are handled by the core. Quick save/load states are available in the in-game overlay.");
    ImGui::Text("Local saves folder");
    ImGui::TextWrapped("%s", (data_directory() / "saves").string().c_str());
    ImGui::Text("Save states folder");
    ImGui::TextWrapped("%s", (data_directory() / "saves" / "states").string().c_str());
    ImGui::TextDisabled("State files record cartridge CRCs so a state cannot silently be loaded into a different game.");
    ImGui::TextDisabled("Rewind is not enabled in this release; its memory cost has not been profiled.");
}
void App::draw_tools() {
    section_title("Core options", "These values are supplied by Mupen64Plus-Next. Only options exposed by the active core are shown.");
    ImGui::Text("Core version: %s", core_.version().c_str());
    if (core_.core_options().empty()) {
        ImGui::TextDisabled("The core has not published any legacy Libretro options.");
    } else {
        for (const auto& option : core_.core_options()) {
            std::vector<const char*> values;
            values.reserve(option.values.size());
            int selected = 0;
            for (std::size_t i = 0; i < option.values.size(); ++i) {
                values.push_back(option.values[i].c_str());
                if (option.values[i] == option.value) selected = static_cast<int>(i);
            }
            if (!values.empty() && ImGui::Combo(option.description.c_str(), &selected, values.data(), static_cast<int>(values.size()))) {
                const auto& value = option.values[static_cast<std::size_t>(selected)];
                if (core_.set_core_option(option.key, value)) {
                    settings_.core_options[option.key] = value;
                    save_settings();
                }
            }
        }
    }
    ImGui::Separator();
    ImGui::TextDisabled("CPU/RSP/RDP debugger panels and frame-advance tracing are not implemented in this release.");
}
void App::draw_logs() {
    section_title("Logs & diagnostics", "Local-only diagnostics. No telemetry is uploaded.");
    const auto log_path = logger().path();
    ImGui::Text("Log file");
    ImGui::TextWrapped("%s", log_path.string().c_str());
    ImGui::TextDisabled("Unhandled Windows exceptions write a .dmp file when minidump support is enabled.");
    if (ImGui::Button("Copy diagnostic report", ImVec2(190, 32))) {
        std::ifstream input(log_path, std::ios::binary);
        std::string report((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        report += "\nSIDD64 version: 0.3.0\nCore: " + core_.version();
        report += "\nFirmware path: " + core_.firmware_path().string();
        report += "\n64DD IPL present: " + std::string(core_.has_64dd_firmware() ? "yes" : "no");
        report += "\nGamepads connected: " + std::to_string(core_.connected_gamepads());
        SDL_SetClipboardText(report.c_str());
        notice_ = "Diagnostic report copied to clipboard.";
    }
    ImGui::SameLine();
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
    ImGui::Text("Version: 0.3.0 integrated N64 core");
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
    ImGui::TextDisabled("Created by Sidd. Not affiliated with Nintendo.");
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
    ImGui::SetNextWindowBgAlpha(0.82f);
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
    if (settings_.show_performance)
        ImGui::Text("Core: %.1f FPS | Frame: %.2f ms | Pads: %d", core_.fps(), core_.frame_time_ms(), core_.connected_gamepads());
    ImGui::TextDisabled("WASD: stick   Arrows: D-pad   Z/X/C: buttons   IJKL: C-buttons   Enter: Start");
    ImGui::Separator();
    ImGui::SetNextItemWidth(90);
    ImGui::InputInt("State slot", &state_slot_);
    state_slot_ = std::clamp(state_slot_, 1, 10);
    ImGui::SameLine();
    if (ImGui::Button("Save state")) {
        if (core_.save_state(static_cast<unsigned>(state_slot_), state_message_)) notice_ = "State saved.";
        else last_error_ = state_message_;
    }
    ImGui::SameLine();
    if (ImGui::Button("Load state")) {
        if (core_.load_state(static_cast<unsigned>(state_slot_), state_message_)) notice_ = "State loaded.";
        else last_error_ = state_message_;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset")) core_.reset_game();
    ImGui::SetNextItemWidth(240);
    ImGui::InputText("Cheat code", cheat_code_.data(), cheat_code_.size());
    ImGui::SameLine();
    if (ImGui::Button("Set cheat") && cheat_code_[0] != '\0') {
        core_.set_cheat(0, true, cheat_code_.data());
        state_message_ = "Sent cheat code to the core's first cheat slot.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear cheats")) core_.clear_cheats();
    if (!state_message_.empty()) ImGui::TextWrapped("%s", state_message_.c_str());
    if (!last_error_.empty()) ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%s", last_error_.c_str());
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
