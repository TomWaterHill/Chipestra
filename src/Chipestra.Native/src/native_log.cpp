// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "native_log.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace {

constexpr std::uintmax_t kMaxLogBytes = 1024 * 1024;

std::filesystem::path LogPath() {
    // CHIPESTRA_LOG_DIR (tests) replaces %LOCALAPPDATA%\Chipestra\logs.
#if defined(_MSC_VER)
    {
        char* dir = nullptr;
        std::size_t dirSize = 0;
        if (_dupenv_s(&dir, &dirSize, "CHIPESTRA_LOG_DIR") == 0 && dir != nullptr) {
            const std::filesystem::path path = std::filesystem::path(dir) / "native.log";
            std::free(dir);
            return path;
        }
    }
#endif
    std::string base;
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, "LOCALAPPDATA") == 0 && buffer != nullptr) {
        base = buffer;
        std::free(buffer);
    }
#else
    if (const char* value = std::getenv("LOCALAPPDATA")) base = value;
#endif
    if (base.empty()) return {};
    return std::filesystem::path(base) / "Chipestra" / "logs" / "native.log";
}

}  // namespace

void AppendNativeLog(const std::string& line) {
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);
    try {
        const std::filesystem::path path = LogPath();
        if (path.empty()) return;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        const std::uintmax_t size = std::filesystem::file_size(path, ec);
        if (!ec && size > kMaxLogBytes) return;
        const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm local{};
#if defined(_MSC_VER)
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        char stamp[32];
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
        std::ofstream out(path, std::ios::app);
        if (out) out << stamp << " " << line << "\n";
    } catch (...) {
    }
}
