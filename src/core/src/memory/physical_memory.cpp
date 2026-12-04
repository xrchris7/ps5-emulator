// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/memory/physical_memory.h"

#include "ps5emu/core/log.h"

#include <algorithm>

namespace ps5emu::core {

PhysicalMemory::PhysicalMemory(std::string name, Size size)
    : name_(std::move(name)), backing_(size) {
    LOG_DEBUG << "created physical store '" << name_ << "' (" << size << " bytes)";
}

void PhysicalMemory::fill(u8 pattern) {
    std::fill(backing_.begin(), backing_.end(), pattern);
}

void PhysicalMemory::check_(PAddr offset, Size n) const {
    if (!contains(offset, n)) {
        LOG_ERROR << "out-of-bounds access on '" << name_ << "': offset " << offset << " + " << n
                  << " bytes exceeds store size " << backing_.size();
        throw std::out_of_range("PhysicalMemory access out of bounds");
    }
}

} // namespace ps5emu::core