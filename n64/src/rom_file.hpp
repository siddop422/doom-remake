#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace sidd64 {
struct RomInfo {
    std::filesystem::path path;
    std::string title;
    std::string region;
    std::string byte_order;
    std::uint64_t file_size = 0;
    std::uint32_t crc1 = 0;
    std::uint32_t crc2 = 0;
    bool is_64dd_disk = false;
};
struct RomLoadResult {
    bool ok = false;
    std::string error;
    RomInfo info;
    std::shared_ptr<std::vector<std::uint8_t>> normalized_bytes;
};
[[nodiscard]] RomLoadResult load_n64_image(const std::filesystem::path& path);
[[nodiscard]] std::string format_bytes(std::uint64_t bytes);
} // namespace sidd64
