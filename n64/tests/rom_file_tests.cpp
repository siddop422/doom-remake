#include "rom_file.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

std::vector<std::uint8_t> make_big_endian_rom() {
    std::vector<std::uint8_t> bytes(0x1000, 0);
    bytes[0] = 0x80;
    bytes[1] = 0x37;
    bytes[2] = 0x12;
    bytes[3] = 0x40;

    constexpr std::uint32_t crc1 = 0x12345678;
    constexpr std::uint32_t crc2 = 0x90ABCDEF;
    for (int i = 0; i < 4; ++i) {
        bytes[0x10 + i] = static_cast<std::uint8_t>(crc1 >> (24 - i * 8));
        bytes[0x14 + i] = static_cast<std::uint8_t>(crc2 >> (24 - i * 8));
    }

    const std::string title = "SIDD64 UNIT TEST";
    std::copy(title.begin(), title.end(), bytes.begin() + 0x20);
    bytes[0x3e] = 'E';
    return bytes;
}

std::vector<std::uint8_t> to_byte_swapped(const std::vector<std::uint8_t>& source) {
    auto output = source;
    for (std::size_t i = 0; i + 1 < output.size(); i += 2) {
        std::swap(output[i], output[i + 1]);
    }
    return output;
}

std::vector<std::uint8_t> to_word_swapped(const std::vector<std::uint8_t>& source) {
    auto output = source;
    for (std::size_t i = 0; i + 3 < output.size(); i += 4) {
        std::swap(output[i], output[i + 3]);
        std::swap(output[i + 1], output[i + 2]);
    }
    return output;
}

void write_file(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    require(file.good(), "Could not create test fixture: " + path.string());
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    require(file.good(), "Could not write test fixture: " + path.string());
}

void verify_cartridge(const std::filesystem::path& path,
                      const std::vector<std::uint8_t>& expected,
                      const std::string& expected_order) {
    const auto result = sidd64::load_n64_image(path);
    require(result.ok, path.extension().string() + " image rejected: " + result.error);
    require(result.normalized_bytes != nullptr, "Cartridge image did not return normalized bytes");
    require(*result.normalized_bytes == expected, "Byte-order normalization mismatch");
    require(result.info.title == "SIDD64 UNIT TEST", "Cartridge title extraction mismatch");
    require(result.info.region == "North America", "Cartridge region extraction mismatch");
    require(result.info.byte_order == expected_order, "Byte-order label mismatch");
    require(result.info.crc1 == 0x12345678, "CRC1 extraction mismatch");
    require(result.info.crc2 == 0x90ABCDEF, "CRC2 extraction mismatch");
    require(!result.info.is_64dd_disk, "Cartridge image marked as 64DD disk");
    require(result.info.file_size == expected.size(), "File-size metadata mismatch");
}

} // namespace

int main() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
        ("SIDD64-RomTests-" + std::to_string(unique));

    try {
        std::filesystem::create_directories(root);
        const auto z64 = make_big_endian_rom();
        const auto v64 = to_byte_swapped(z64);
        const auto n64 = to_word_swapped(z64);

        write_file(root / "fixture.z64", z64);
        write_file(root / "fixture.v64", v64);
        write_file(root / "fixture.n64", n64);
        write_file(root / "fixture.r64", z64);
        write_file(root / "fixture.rom", z64);

        verify_cartridge(root / "fixture.z64", z64, "Big-endian (.z64)");
        verify_cartridge(root / "fixture.v64", z64, "Byte-swapped (.v64)");
        verify_cartridge(root / "fixture.n64", z64, "Little-endian word-swapped (.n64)");
        verify_cartridge(root / "fixture.r64", z64, "Big-endian (.z64)");
        verify_cartridge(root / "fixture.rom", z64, "Big-endian (.z64)");

        write_file(root / "bad.rom", std::vector<std::uint8_t>(0x1000, 0));
        const auto bad = sidd64::load_n64_image(root / "bad.rom");
        require(!bad.ok, "Invalid cartridge magic was accepted");

        write_file(root / "short.z64", std::vector<std::uint8_t>(0x20, 0));
        const auto short_file = sidd64::load_n64_image(root / "short.z64");
        require(!short_file.ok, "A short file was accepted as a cartridge");

        write_file(root / "disk.ndd", std::vector<std::uint8_t>(512, 0x5a));
        const auto disk = sidd64::load_n64_image(root / "disk.ndd");
        require(disk.ok, "64DD disk image was not recognized");
        require(disk.info.is_64dd_disk, "64DD image was not marked as a disk");
        require(disk.info.byte_order == "64DD disk image", "64DD image label mismatch");
        require(disk.normalized_bytes != nullptr, "64DD image bytes were not loaded");
        require(disk.normalized_bytes->size() == 512, "64DD image byte count mismatch");
        require(std::all_of(disk.normalized_bytes->begin(), disk.normalized_bytes->end(),
                            [](std::uint8_t value) { return value == 0x5a; }),
                "64DD image data was not preserved");

        require(sidd64::format_bytes(1) == "1 bytes", "Byte formatter mismatch");
        require(sidd64::format_bytes(1024) == "1.0 KiB", "KiB formatter mismatch");
        require(sidd64::format_bytes(1024 * 1024) == "1.00 MiB", "MiB formatter mismatch");

        std::filesystem::remove_all(root);
        std::cout << "SIDD64 ROM loader tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
        std::cerr << "SIDD64 ROM loader tests failed: " << error.what() << '\n';
        return 1;
    }
}
