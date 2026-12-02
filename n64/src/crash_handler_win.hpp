#pragma once
#include <filesystem>
namespace sidd64 {
void install_crash_handler(const std::filesystem::path& dump_directory);
}
