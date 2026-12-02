#pragma once
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
namespace sidd64 {
class Logger {
public:
    bool open(const std::filesystem::path& file_path);
    void info(const std::string& message);
    void warning(const std::string& message);
    void error(const std::string& message);
    [[nodiscard]] std::filesystem::path path() const;
private:
    void write(const char* level, const std::string& message);
    mutable std::mutex mutex_;
    std::filesystem::path path_;
    std::ofstream stream_;
};
Logger& logger();
} // namespace sidd64
