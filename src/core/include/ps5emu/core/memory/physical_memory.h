// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A contiguous block of host memory acting as a backing store for guest
// regions. This is the emulator's "physical RAM": guest physical addresses are
// byte offsets into these stores.
#pragma once

#include "ps5emu/core/types.h"

#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace ps5emu::core {

class PhysicalMemory {
public:
    PhysicalMemory(std::string name, Size size);

    PhysicalMemory(const PhysicalMemory &) = delete;
    PhysicalMemory &operator=(const PhysicalMemory &) = delete;
    PhysicalMemory(PhysicalMemory &&) noexcept = default;
    PhysicalMemory &operator=(PhysicalMemory &&) noexcept = default;

    [[nodiscard]] const std::string &name() const { return name_; }
    [[nodiscard]] Size size() const { return backing_.size(); }
    [[nodiscard]] u8 *data() { return backing_.data(); }
    [[nodiscard]] const u8 *data() const { return backing_.data(); }

    // Typed accessors, bounds-checked. These are the debug-friendly helpers;
    // the hot path (AddressSpace::read/write) translates once, then memcpys.
    template <typename T> [[nodiscard]] T read(PAddr offset) const {
        static_assert(sizeof(T) <= 64, "refusing to read objects larger than 64 bytes");
        check_(offset, sizeof(T));
        T value{};
        std::memcpy(&value, backing_.data() + offset, sizeof(T));
        return value;
    }

    template <typename T> void write(PAddr offset, T value) {
        static_assert(sizeof(T) <= 64, "refusing to write objects larger than 64 bytes");
        check_(offset, sizeof(T));
        std::memcpy(backing_.data() + offset, &value, sizeof(T));
    }

    // Overwrites the whole store with `pattern` (useful for zero-init and for
    // clearing VRAM-like scratch stores).
    void fill(u8 pattern);

private:
    [[nodiscard]] bool contains(PAddr offset, Size n) const {
        return offset <= backing_.size() && n <= backing_.size() - offset;
    }

    // Logs and throws std::out_of_range when the access leaves the store.
    void check_(PAddr offset, Size n) const;

    std::string name_;
    std::vector<u8> backing_;
};

} // namespace ps5emu::core