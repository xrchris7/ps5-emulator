// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/memory/physical_memory.h"

#include <stdexcept>

using namespace ps5emu::core;

TEST(PhysicalMemory, WriteReadRoundtrip) {
    PhysicalMemory store("test", PageSize);
    store.write<u32>(0, 0xDEADBEEFu);
    CHECK_EQ(store.read<u32>(0), 0xDEADBEEFu);

    store.write<u64>(100, 0x1122334455667788ull);
    CHECK_EQ(store.read<u64>(100), 0x1122334455667788ull);

    CHECK_EQ(store.size(), static_cast<Size>(PageSize));
}

TEST(PhysicalMemory, FillSetsWholeStore) {
    PhysicalMemory store("fill", 8192);
    store.fill(0xAB);
    CHECK_EQ(static_cast<int>(store.read<u8>(0)), 0xAB);
    CHECK_EQ(static_cast<int>(store.read<u8>(8191)), 0xAB);
    CHECK_EQ(store.name(), "fill");
}

TEST(PhysicalMemory, OutOfBoundsReadThrows) {
    PhysicalMemory store("small", 16);
    bool threw = false;
    try {
        (void)store.read<u32>(15); // crosses the end
    } catch (const std::out_of_range &) {
        threw = true;
    }
    CHECK_TRUE(threw);
}

TEST(PhysicalMemory, OutOfBoundsWriteThrows) {
    PhysicalMemory store("small", 16);
    bool threw = false;
    try {
        store.write<u64>(12, 0x1234); // 12 + 8 > 16
    } catch (const std::out_of_range &) {
        threw = true;
    }
    CHECK_TRUE(threw);
}