#include "app.hpp"
#include "logger.hpp"
#include <algorithm>
#include <commdlg.h>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <windows.h>
#include <shellapi.h>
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

App::App(SDL_Window* window, SDL_Renderer* renderer, Settings& settings,
         std::filesystem::path settings_path)
    : window_(window), renderer_(renderer), settings_(settings), settings_path_(std::move(settings_path)) {}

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
        L"Nintendo 64 images (*.z64;*.n64;*.v64;*.ndd)\0*.z64;*.n64;*.v64;*.ndd\0"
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
    settings_.last_rom = path;
    save_settings();
    if (loaded.info.is_64dd_disk) {
        notice_ = "64DD disk image recognized. A compatible IPL/cartridge and the N64 core are still required.";
        logger().info("64DD disk image recognized: " + path.string());
    } else {
        notice_ = "N64 header validated and byte order normalized. Game execution is unavailable until the core is integrated.";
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
    ImGui::TextDisabled("BUILD 0.1.0  |  CORE PENDING");
    ImGui::TextDisabled("No game files included");
    ImGui::EndChild();
}

void App::draw_home() {
    section_title("Overview", "Your N64 library and system status in one place.");
    ImGui::BeginChild("hero", ImVec2(0, 144), true);
    ImGui::TextColored(ImVec4(0.35f, 0.80f, 0.98f, 1.0f), "SIDD64");
    ImGui::SameLine();
    ImGui::TextDisabled("DEVELOPMENT BUILD");
    ImGui::Spacing();
    ImGui::Text("Native Windows frontend foundation");
    ImGui::TextWrapped("The interface, portable settings, ROM header validation and crash logging are active. The actual N64 CPU/RSP/RDP/audio core is not connected in this milestone, so validated images cannot be played yet.");
    ImGui::Spacing();
    if (ImGui::Button("Open N64 image", ImVec2(160, 34))) open_rom_dialog();
    ImGui::SameLine();
    if (ImGui::Button("View core plan", ImVec2(140, 34))) page_ = Page::About;
    ImGui::EndChild();

    ImGui::Spacing();
    ImGui::Columns(3, "overview_stats", false);
    ImGui::BeginChild("stat_roms", ImVec2(0, 76), true);
    ImGui::TextDisabled("LIBRARY ITEMS"); ImGui::Text("%zu", library_.size());
    ImGui::EndChild();
    ImGui::NextColumn();
    ImGui::BeginChild("stat_frontend", ImVec2(0, 76), true);
    ImGui::TextDisabled("FRONTEND"); ImGui::Text("Ready");
    ImGui::EndChild();
    ImGui::NextColumn();
    ImGui::BeginChild("stat_core", ImVec2(0, 76), true);
    ImGui::TextDisabled("N64 CORE");
    ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.30f, 1.0f), "Pending");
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
    section_title("Game library", "Add your own cartridge dumps or 64DD disk images. Nothing copyrighted is bundled.");
    if (ImGui::Button("Add image", ImVec2(130, 34))) open_rom_dialog();
    ImGui::Spacing();
    if (library_.empty()) {
        ImGui::BeginChild("empty_library", ImVec2(0, 150), true);
        ImGui::Text("Your library is empty.");
        ImGui::TextDisabled("Cartridge byte orders: .z64, .v64 and .n64. 64DD disk images: .ndd.");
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
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(item.title.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(item.region.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::TextUnformatted(format_bytes(item.file_size).c_str());
            ImGui::TableSetColumnIndex(3); ImGui::TextUnformatted(item.byte_order.c_str());
            ImGui::TableSetColumnIndex(4); ImGui::Text("%s / %s", hex32(item.crc1).c_str(), hex32(item.crc2).c_str());
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::TextDisabled("Files are validated only. Launching is disabled until a real N64 core is integrated.");
}

void App::draw_graphics() {
    section_title("Graphics", "Choose the desktop presentation driver and prepare per-game renderer profiles.");
    ImGui::Text("Desktop output backend");
    ImGui::SetNextItemWidth(280);
    if (ImGui::BeginCombo("##output_backend", settings_.output_renderer.c_str())) {
        if (ImGui::Selectable("auto", settings_.output_renderer == "auto")) settings_.output_renderer = "auto";
        const int count = SDL_GetNumRenderDrivers();
        for (int i = 0; i < count; ++i) {
            const char* name = SDL_GetRenderDriver(i);
            if (name && ImGui::Selectable(name, settings_.output_renderer == name)) settings_.output_renderer = name;
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Restart the app to recreate the SDL presentation renderer.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Planned N64 rendering paths");
    unavailable_feature("Vulkan RDP acceleration", "Core integration pending");
    unavailable_feature("OpenGL presentation", "Available when SDL build exposes it");
    unavailable_feature("Direct3D 11 presentation", "Available when SDL build exposes it");
    unavailable_feature("Software output", "Available when SDL build exposes it");
    ImGui::Spacing();
    ImGui::TextWrapped("Desktop presentation APIs are not interchangeable with N64 RDP emulation. The core must emulate the RDP; the frontend presents its output.");
    ImGui::Spacing();
    ImGui::Checkbox("VSync", &settings_.vsync);
    ImGui::Checkbox("Show performance overlay", &settings_.show_performance);
    ImGui::Checkbox("Low-power UI mode", &settings_.low_power_mode);
    if (ImGui::Button("Save graphics settings")) save_settings();
}

void App::draw_audio() {
    section_title("Audio", "Audio device selection, latency and N64 AI/DAC settings will connect to the core.");
    unavailable_feature("Audio device selector", "Core/audio pipeline pending");
    unavailable_feature("Latency and buffer size", "Core/audio pipeline pending");
    unavailable_feature("Volume and mute", "Core/audio pipeline pending");
    unavailable_feature("Audio sync / resampling", "Core/audio pipeline pending");
    ImGui::TextDisabled("No audio is generated by this frontend-only milestone.");
}
void App::draw_controllers() {
    section_title("Controllers", "Four-player input layout with keyboard and gamepad mapping.");
    unavailable_feature("Player 1 mapping", "Input bridge pending");
    unavailable_feature("Player 2 mapping", "Input bridge pending");
    unavailable_feature("Player 3 mapping", "Input bridge pending");
    unavailable_feature("Player 4 mapping", "Input bridge pending");
    unavailable_feature("Controller pak / rumble", "Peripheral emulation pending");
}
void App::draw_saves() {
    section_title("Saves & states", "Battery saves, snapshots and rewind must be serialized by the emulation core.");
    unavailable_feature("Save state slots", "Core serialization pending");
    unavailable_feature("Load state", "Core serialization pending");
    unavailable_feature("Rewind buffer", "Deterministic snapshots pending");
    unavailable_feature("Auto-save and backups", "Save manager pending");
    unavailable_feature("EEPROM / SRAM / FlashRAM / Controller Pak", "Save-device emulation pending");
}
void App::draw_tools() {
    section_title("Tools & debugger", "Diagnostics designed to attach to CPU, RSP, RDP and device state.");
    unavailable_feature("CPU register viewer", "N64 CPU integration pending");
    unavailable_feature("RSP / RDP inspector", "Core integration pending");
    unavailable_feature("Memory viewer and breakpoints", "Debugger API pending");
    unavailable_feature("Frame advance and trace", "Scheduler/debug API pending");
    unavailable_feature("Cheats and achievements", "Game identity + core hooks pending");
    unavailable_feature("Netplay and input recording", "Deterministic synchronization pending");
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
    section_title("About SIDD64", "A compact, native N64 emulator project with a custom frontend.");
    ImGui::Text("Project: SIDD64");
    ImGui::Text("Version: 0.1.0 frontend milestone");
    ImGui::Text("Frontend: C++20 + Dear ImGui + SDL3");
    ImGui::Text("Target: Windows 10/11 x64");
    ImGui::Text("Core: not yet integrated");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Core integration direction");
    ImGui::BulletText("Evaluate the ares Nintendo 64 subsystem as the primary core foundation.");
    ImGui::BulletText("Keep a host interface for Vulkan, OpenGL, Direct3D 11 and software output.");
    ImGui::BulletText("Keep desktop presentation APIs separate from emulated RDP implementations.");
    ImGui::BulletText("Add 64DD only with disk, IPL and pairing tests.");
    ImGui::Spacing();
    ImGui::TextWrapped("The 20 MiB extracted-size target is a measured release gate. ROMs, disks, saves, logs, crash dumps, shader caches and texture packs are external data, not bundled.");
    ImGui::Spacing();
    ImGui::TextDisabled("Created by Sidd with AI-assisted development. Not affiliated with Nintendo.");
}

void App::draw() {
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
    ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.30f, 1.0f), "CORE NOT CONNECTED");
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
