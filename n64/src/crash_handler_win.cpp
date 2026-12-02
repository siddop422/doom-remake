#include "crash_handler_win.hpp"
#include "logger.hpp"
#include <windows.h>
#include <dbghelp.h>
#include <cstdlib>
#include <exception>
#include <filesystem>
namespace sidd64 {
namespace {
std::filesystem::path g_dump_directory;
LONG WINAPI unhandled_exception(EXCEPTION_POINTERS* exception_info) {
#ifdef SIDD64_ENABLE_MINIDUMPS
    std::error_code ec;
    std::filesystem::create_directories(g_dump_directory, ec);
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t name[96]{};
    swprintf_s(name, L"SIDD64-crash-%04u%02u%02u-%02u%02u%02u.dmp",
               time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
    const auto path = g_dump_directory / name;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION info{};
        info.ThreadId = GetCurrentThreadId();
        info.ExceptionPointers = exception_info;
        info.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                          MiniDumpWithThreadInfo, &info, nullptr, nullptr);
        CloseHandle(file);
        logger().error("Unhandled exception. Minidump: " + path.string());
    } else logger().error("Unhandled exception. Could not create minidump.");
#else
    (void)exception_info;
    logger().error("Unhandled exception. Minidump support is disabled.");
#endif
    return EXCEPTION_EXECUTE_HANDLER;
}
} // namespace
void install_crash_handler(const std::filesystem::path& dump_directory) {
    g_dump_directory = dump_directory;
    SetUnhandledExceptionFilter(unhandled_exception);
    std::set_terminate([] {
        logger().error("std::terminate called; terminating process.");
        std::abort();
    });
}
} // namespace sidd64
