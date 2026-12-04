// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/log.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>

namespace ps5emu::core {

namespace {

LogLevel g_level = LogLevel::Info;
std::mutex g_mutex;

// Last path component — keeps log lines short regardless of build layout.
const char *basename_of(const char *path) {
    const char *slash = std::strrchr(path, '/');
    const char *backslash = std::strrchr(path, '\\');
    if (backslash != nullptr && (slash == nullptr || backslash > slash)) {
        slash = backslash;
    }
    return slash != nullptr ? slash + 1 : path;
}

const char *color_for(LogLevel level) {
    switch (level) {
    case LogLevel::Warn:
        return "\x1b[33m";
    case LogLevel::Error:
        return "\x1b[31m";
    case LogLevel::Debug:
    case LogLevel::Trace:
        return "\x1b[90m";
    default:
        return "";
    }
}

} // namespace

const char *log_level_name(LogLevel level) {
    switch (level) {
    case LogLevel::Trace:
        return "TRACE";
    case LogLevel::Debug:
        return "DEBUG";
    case LogLevel::Info:
        return "INFO ";
    case LogLevel::Warn:
        return "WARN ";
    case LogLevel::Error:
        return "ERROR";
    case LogLevel::Off:
        return "OFF  ";
    }
    return "?????";
}

void set_log_level(LogLevel level) {
    g_level = level;
}

LogLevel log_level() {
    return g_level;
}

LogStream::LogStream(LogLevel level, const char *file, int line)
    : level_(level), file_(file), line_(line) {}

LogStream::~LogStream() {
    if (static_cast<int>(level_) < static_cast<int>(g_level)) {
        return; // filtered out
    }

    // Local timestamp with milliseconds.
    const auto now = std::chrono::system_clock::now();
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &t);
#else
    localtime_r(&t, &tm_buf);
#endif
    char time_buf[24];
    std::snprintf(time_buf, sizeof(time_buf), "%02d:%02d:%02d.%03d", tm_buf.tm_hour, tm_buf.tm_min,
                  tm_buf.tm_sec, static_cast<int>(ms.count()));

    std::string line;
    line += color_for(level_);
    line += "[";
    line += time_buf;
    line += " ";
    line += log_level_name(level_);
    line += "] ";
    line += basename_of(file_);
    line += ":";
    line += std::to_string(line_);
    line += ": ";
    line += buffer_.str();
    line += "\n";
    if (color_for(level_)[0] != '\0') {
        line += "\x1b[0m";
    }

    const std::lock_guard<std::mutex> lock(g_mutex);
    std::fwrite(line.data(), 1, line.size(), stderr);
}

} // namespace ps5emu::core