// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/log.h"

int main() {
    // Several tests exercise expected-failure paths that log errors; keep the
    // harness output clean (assertions report any real problems).
    ps5emu::core::set_log_level(ps5emu::core::LogLevel::Off);
    return tf::run_all();
}