# Copyright (c) 2026 ps5-emulator contributors
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(ps5emu_gpu STATIC src/null_device.cpp src/factory.cpp src/gnm/command_processor.cpp)

target_include_directories(ps5emu_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(ps5emu_gpu PUBLIC ps5emu_core)
target_compile_features(ps5emu_gpu PUBLIC cxx_std_20)

if(PS5EMU_VULKAN_AVAILABLE)
    target_sources(ps5emu_gpu PRIVATE src/vulkan/vulkan_device.cpp)
    target_link_libraries(ps5emu_gpu PUBLIC Vulkan::Vulkan)
    # Consumers (tests) can detect the backend at compile time.
    target_compile_definitions(ps5emu_gpu PUBLIC PS5EMU_ENABLE_VULKAN)
    message(STATUS "gpu: Vulkan backend sources enabled")
endif()