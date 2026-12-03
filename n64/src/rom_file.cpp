#include "rom_file.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace sidd64 {
namespace {
constexpr std::uint64_t kMaxImageBytes = 512ull * 1024ull * 1024ull;
constexpr std::size_t kHeaderBytes = 0x40;

std::string upper_ascii(std::string value) {
    for (char& ch : value) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return value;
}
std::string trim_title(const std::uint8_t* bytes, std::size_t count) {
    std::string title;
    title.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto ch = bytes[i];
        if (ch == 0) break;
        title.push_back(ch >= 0x20 && ch <= 0x7e ? static_cast<char>(ch) : ' ');
    }
    while (!title.empty() && title.back() == ' ') title.pop_back();
    while (!title.empty() && title.front() == ' ') title.erase(title.begin());
    return title.empty() ? "Untitled N64 image" : title;
}
std::string region_name(std::uint8_t code) {
    switch (code) {
        case 'A': return "Asia";
        case 'B': return "Brazil";
        case 'C': return "China";
        case 'D': return "Germany";
        case 'E': return "North America";
        case 'F': return "France";
        case 'I': return "Italy";
        case 'J': return "Japan";
        case 'K': return "Korea";
        case 'P': return "Europe (PAL)";
        case 'S': return "Spain";
        case 'U': return "Australia";
        case 'W': return "Scandinavia";
        case 'X': case 'Y': return "Europe";
        default: return "Unknown";
    }
}
std::uint32_t read_be32(const std::vector<std::uint8_t>& data, std::size_t offset) {
    return (static_cast<std::uint32_t>(data[offset]) << 24) |
           (static_cast<std::uint32_t>(data[offset + 1]) << 16) |
           (static_cast<std::uint32_t>(data[offset + 2]) << 8) |
           static_cast<std::uint32_t>(data[offset + 3]);
}
} // namespace

RomLoadResult load_n64_image(const std::filesystem::path& path) {
    RomLoadResult result;
    result.info.path = path;
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) { result.error = "Could not read file size: " + ec.message(); return result; }
    if (size == 0) { result.error = "The selected file is empty."; return result; }
    if (size > kMaxImageBytes) { result.error = "Image exceeds the 512 MiB safety limit."; return result; }
    result.info.file_size = size;

    const auto ext = upper_ascii(path.extension().string());
    if (ext == ".NDD") {
        auto disk = std::make_shared<std::vector<std::uint8_t>>(static_cast<std::size_t>(size));
        std::ifstream disk_file(path, std::ios::binary);
        if (!disk_file) { result.error = "Could not open the 64DD disk image."; return result; }
        disk_file.read(reinterpret_cast<char*>(disk->data()), static_cast<std::streamsize>(disk->size()));
        if (!disk_file || static_cast<std::size_t>(disk_file.gcount()) != disk->size()) {
            result.error = "The 64DD disk image could not be read completely.";
            return result;
        }
        result.info.is_64dd_disk = true;
        result.info.byte_order = "64DD disk image (.ndd)";
        result.info.title = path.stem().string();
        result.info.region = "Nintendo 64DD; user-supplied IPL may be required";
        result.normalized_bytes = std::move(disk);
        result.ok = true;
        return result;
    }
    if (ext == ".ZIP" || ext == ".7Z" || ext == ".RAR") {
        result.error = "Archives are not supported in this first milestone. Extract the image first.";
        return result;
    }

    auto data = std::make_shared<std::vector<std::uint8_t>>(static_cast<std::size_t>(size));
    std::ifstream file(path, std::ios::binary);
    if (!file) { result.error = "Could not open the selected file."; return result; }
    file.read(reinterpret_cast<char*>(data->data()), static_cast<std::streamsize>(data->size()));
    if (!file || static_cast<std::size_t>(file.gcount()) != data->size()) {
        result.error = "The file could not be read completely.";
        return result;
    }
    if (data->size() < kHeaderBytes) {
        result.error = "The file is too small to contain a Nintendo 64 cartridge header.";
        return result;
    }

    const std::array<std::uint8_t, 4> magic = {(*data)[0], (*data)[1], (*data)[2], (*data)[3]};
    if (magic == std::array<std::uint8_t, 4>{0x80, 0x37, 0x12, 0x40}) {
        result.info.byte_order = "Big-endian (.z64)";
    } else if (magic == std::array<std::uint8_t, 4>{0x37, 0x80, 0x40, 0x12}) {
        result.info.byte_order = "Byte-swapped (.v64)";
        for (std::size_t i = 0; i + 1 < data->size(); i += 2) std::swap((*data)[i], (*data)[i + 1]);
    } else if (magic == std::array<std::uint8_t, 4>{0x40, 0x12, 0x37, 0x80}) {
        result.info.byte_order = "Little-endian word-swapped (.n64)";
        for (std::size_t i = 0; i + 3 < data->size(); i += 4) {
            std::swap((*data)[i], (*data)[i + 3]);
            std::swap((*data)[i + 1], (*data)[i + 2]);
        }
    } else {
        result.error = "Unrecognized N64 header. Expected z64, v64, or n64 byte-order magic.";
        return result;
    }

    result.info.title = trim_title(data->data() + 0x20, 20);
    result.info.region = region_name((*data)[0x3e]);
    result.info.crc1 = read_be32(*data, 0x10);
    result.info.crc2 = read_be32(*data, 0x14);
    result.normalized_bytes = std::move(data);
    result.ok = true;
    return result;
}

std::string format_bytes(std::uint64_t bytes) {
    std::ostringstream out;
    if (bytes >= 1024ull * 1024ull)
        out << std::fixed << std::setprecision(2) << (static_cast<double>(bytes) / (1024.0 * 1024.0)) << " MiB";
    else if (bytes >= 1024ull)
        out << std::fixed << std::setprecision(1) << (static_cast<double>(bytes) / 1024.0) << " KiB";
    else out << bytes << " bytes";
    return out.str();
}
} // namespace sidd64
