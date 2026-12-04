# Copyright (c) 2026 ps5-emulator contributors
# SPDX-License-Identifier: GPL-3.0-or-later

add_executable(
    ps5emu_tests
    test_main.cpp
    test_physical_memory.cpp
    test_virtual_memory.cpp
    test_address_space.cpp
    test_hle_cpu.cpp
    test_simple_cpu.cpp
    test_elf_loader.cpp
    test_input.cpp
    test_sce_modules.cpp
    test_dualsense.cpp
    test_gnm.cpp
    test_sfo_vfs.cpp)

target_link_libraries(ps5emu_tests PRIVATE ps5emu_core ps5emu_gpu)

if(PS5EMU_VULKAN_AVAILABLE)
    target_sources(ps5emu_tests PRIVATE test_vulkan.cpp)
endif()

add_test(NAME unit_tests COMMAND ps5emu_tests)