# Copyright (c) 2026 ps5-emulator contributors
# SPDX-License-Identifier: GPL-3.0-or-later

add_executable(ps5emu main.cpp)
target_link_libraries(ps5emu PRIVATE ps5emu_core ps5emu_gpu)