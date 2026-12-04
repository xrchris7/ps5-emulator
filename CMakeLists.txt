# Copyright (c) 2026 ps5-emulator contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Top-level build definition for ps5-emulator.

cmake_minimum_required(VERSION 3.16)

project(
    ps5-emulator
    VERSION 0.3.0
    DESCRIPTION "Open-source PS5 emulator research platform"
    LANGUAGES CXX)

# --- Build defaults ----------------------------------------------------------
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE
        Release
        CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE
             PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Predictable output locations.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# --- Options -----------------------------------------------------------------
option(PS5EMU_ENABLE_VULKAN "Build the Vulkan GPU backend" ON)
option(PS5EMU_BUILD_TESTS "Build the unit test suite" ON)
option(PS5EMU_ENABLE_SANITIZERS
       "Enable AddressSanitizer + UndefinedBehaviorSanitizer (GCC/Clang; use with Debug)" OFF)

if(PS5EMU_ENABLE_SANITIZERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=address,undefined)
        message(STATUS "Sanitizers       : ASan + UBSan ENABLED")
    else()
        message(WARNING "PS5EMU_ENABLE_SANITIZERS is only supported on GCC/Clang — ignoring")
    endif()
endif()

# --- Dependencies ------------------------------------------------------------
# Vulkan is optional: when the SDK is not found the project still builds with
# the Null GPU backend so core development can continue everywhere.
set(PS5EMU_VULKAN_AVAILABLE OFF)
if(PS5EMU_ENABLE_VULKAN)
    find_package(Vulkan QUIET)
    if(Vulkan_FOUND)
        set(PS5EMU_VULKAN_AVAILABLE ON)
        message(STATUS "Vulkan backend   : ENABLED (${Vulkan_LIBRARY})")
    else()
        message(
            WARNING
            "PS5EMU_ENABLE_VULKAN=ON but no Vulkan SDK was found.\n"
            "  Falling back to the Null GPU backend. Install the Vulkan SDK "
            "(https://vulkan.lunarg.com/sdk) or reconfigure with "
            "-DPS5EMU_ENABLE_VULKAN=OFF to silence this warning.")
    endif()
else()
    message(STATUS "Vulkan backend   : DISABLED by option")
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# --- Modules -------------------------------------------------------------------
add_subdirectory(src)

if(PS5EMU_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

message(STATUS "")
message(STATUS "ps5-emulator ${PROJECT_VERSION} configuration summary")
message(STATUS "  Build type         : ${CMAKE_BUILD_TYPE}")
message(STATUS "  Vulkan backend     : ${PS5EMU_VULKAN_AVAILABLE}")
message(STATUS "  Unit tests         : ${PS5EMU_BUILD_TESTS}")
message(STATUS "")