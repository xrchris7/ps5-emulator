# Copyright (c) 2026 ps5-emulator contributors
# SPDX-License-Identifier: GPL-3.0-or-later

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/include/ps5emu/core/version.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/generated/ps5emu/core/version.h @ONLY)

add_library(
    ps5emu_core
    STATIC src/log.cpp src/memory/physical_memory.cpp
    src/memory/virtual_memory.cpp src/memory/address_space.cpp src/cpu/simple_cpu.cpp
    src/hle/hle.cpp src/hle/sce_modules.cpp src/loader/elf_loader.cpp
    src/loader/sfo.cpp src/loader/vfs.cpp)

target_include_directories(ps5emu_core
                           PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                                  $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>)

target_compile_features(ps5emu_core PUBLIC cxx_std_20)