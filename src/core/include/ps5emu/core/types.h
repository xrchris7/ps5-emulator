// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Core value types shared by every ps5-emulator module.
#pragma once

#include <cstddef>
#include <cstdint>

namespace ps5emu::core {

// Fixed-width integer aliases (shorter than std::uintN_t at call sites).
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

// An address in the emulated ("guest") address space.
using VAddr = u64;
// A byte offset into a physical backing store.
using PAddr = u64;
using Size = std::size_t;

// Classic 4 KiB page, matching the host and typical console MMU configuration.
inline constexpr Size PageSize = 4096;
inline constexpr Size PageMask = PageSize - 1;

[[nodiscard]] constexpr bool is_page_aligned(VAddr addr) {
    return (addr & PageMask) == 0;
}

[[nodiscard]] constexpr VAddr page_floor(VAddr addr) {
    return addr & ~PageMask;
}

[[nodiscard]] constexpr VAddr page_ceil(VAddr addr) {
    return (addr + PageMask) & ~PageMask;
}

// `alignment` must be a power of two.
[[nodiscard]] constexpr Size align_up(Size value, Size alignment) {
    return (value + alignment - 1) / alignment * alignment;
}

// Page protections. The values double as bit flags, so combinations compose
// with the bitwise-or operator defined below.
enum class Protection : u8 {
    None = 0,
    Read = 1,
    Write = 2,
    ReadWrite = 3,
    Execute = 4,
    ReadExecute = 5,
    ReadWriteExecute = 7,
};

[[nodiscard]] constexpr bool can_read(Protection p) {
    return (static_cast<u8>(p) & 1) != 0;
}

[[nodiscard]] constexpr bool can_write(Protection p) {
    return (static_cast<u8>(p) & 2) != 0;
}

[[nodiscard]] constexpr bool can_execute(Protection p) {
    return (static_cast<u8>(p) & 4) != 0;
}

[[nodiscard]] constexpr Protection operator|(Protection lhs, Protection rhs) {
    return static_cast<Protection>(static_cast<u8>(lhs) | static_cast<u8>(rhs));
}

} // namespace ps5emu::core