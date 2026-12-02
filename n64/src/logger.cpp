#include "logger.hpp"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
namespace sidd64 {
bool Logger::open(const std::filesystem::path& file_path) {
    std::lock_guard lock(mutex_);
    path_ = file_path;
    std::error_code ec;
    std::filesystem::create_directories(path_.parent_path(), ec);
    if (ec) return false;
    const auto old_size = std::filesystem::file_size(path_, ec);
    if (!ec && old_size > 2ull * 1024ull * 1024ull) {
        auto backup = path_;
        backup += ".1";
        std::filesystem::remove(backup, ec);
        ec.clear();
        std::filesystem::rename(path_, backup, ec);
    }
    stream_.open(path_, std::ios::out | std::ios::app);
    return stream_.good();
}
void Logger::write(const char* level, const std::string& message) {
    std::lock_guard lock(mutex_);
    if (!stream_) return;
    const auto now = std::chrono::system_clock::now();
    const std::time_t raw = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_s(&local, &raw);
    stream_ << std::put_time(&local, "%Y-%m-%d %H:%M:%S")
            << " [" << level << "] " << message << '\n';
    stream_.flush();
}
void Logger::info(const std::string& message) { write("INFO", message); }
void Logger::warning(const std::string& message) { write("WARN", message); }
void Logger::error(const std::string& message) { write("ERROR", message); }
std::filesystem::path Logger::path() const {
    std::lock_guard lock(mutex_);
    return path_;
}
Logger& logger() { static Logger instance; return instance; }
} // namespace sidd64
