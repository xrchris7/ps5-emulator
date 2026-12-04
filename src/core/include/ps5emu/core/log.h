// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minimal streaming logger used across all modules.
//
// Usage:
//     LOG_INFO << "committed region " << std::hex << options.base;
//
// Output goes to stderr with a timestamp, level and source location. The level
// is process-wide and set once at startup (default: Info).
#pragma once

#include <sstream>

namespace ps5emu::core {

enum class LogLevel : int {
    Trace = 0,
    Debug,
    Info,
    Warn,
    Error,
    Off,
};

[[nodiscard]] const char *log_level_name(LogLevel level);

void set_log_level(LogLevel level);
[[nodiscard]] LogLevel log_level();

// Streams a formatted message; flushes on destruction.
class LogStream {
public:
    LogStream(LogLevel level, const char *file, int line);
    ~LogStream();

    LogStream(const LogStream &) = delete;
    LogStream &operator=(const LogStream &) = delete;

    [[nodiscard]] std::ostringstream &stream() { return buffer_; }

private:
    LogLevel level_;
    const char *file_;
    int line_;
    std::ostringstream buffer_;
};

} // namespace ps5emu::core

// Streaming macros: LOG_INFO << "message" << value;
#define LOG_TRACE                                                                                  \
    ::ps5emu::core::LogStream(::ps5emu::core::LogLevel::Trace, __FILE__, __LINE__).stream()
#define LOG_DEBUG                                                                                  \
    ::ps5emu::core::LogStream(::ps5emu::core::LogLevel::Debug, __FILE__, __LINE__).stream()
#define LOG_INFO                                                                                   \
    ::ps5emu::core::LogStream(::ps5emu::core::LogLevel::Info, __FILE__, __LINE__).stream()
#define LOG_WARN                                                                                   \
    ::ps5emu::core::LogStream(::ps5emu::core::LogLevel::Warn, __FILE__, __LINE__).stream()
#define LOG_ERROR                                                                                  \
    ::ps5emu::core::LogStream(::ps5emu::core::LogLevel::Error, __FILE__, __LINE__).stream()
