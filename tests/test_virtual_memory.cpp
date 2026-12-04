// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/memory/virtual_memory.h"

using namespace ps5emu::core;

TEST(VirtualMemory, MapAndTranslate) {
    PhysicalMemory store("store", 2 * PageSize);
    VirtualMemoryManager vmm;

    REQUIRE_TRUE(vmm.map(0x10000, 2 * PageSize, &store, 0, Protection::ReadWrite));

    Translation t = vmm.translate(0x10000);
    REQUIRE_TRUE(t.valid());
    CHECK_TRUE(t.memory == &store);
    CHECK_EQ(t.offset, static_cast<PAddr>(0));
    CHECK_TRUE(can_read(t.protection));

    // Offset inside the second page.
    t = vmm.translate(0x10000 + PageSize + 7);
    CHECK_EQ(t.offset, static_cast<PAddr>(PageSize + 7));

    // Anything outside the mapping is invalid.
    CHECK_FALSE(vmm.translate(0x20000).valid());
    CHECK_FALSE(vmm.translate(0xFF00).valid());
    CHECK_EQ(vmm.mapped_page_count(), static_cast<Size>(2));
}

TEST(VirtualMemory, RejectsOverlappingMaps) {
    PhysicalMemory a("a", PageSize);
    PhysicalMemory b("b", 2 * PageSize);
    VirtualMemoryManager vmm;

    REQUIRE_TRUE(vmm.map(0x20000, PageSize, &a, 0, Protection::ReadWrite));
    CHECK_FALSE(vmm.map(0x1F000, 2 * PageSize, &b, 0, Protection::ReadWrite)); // overlaps
    CHECK_EQ(vmm.mapped_page_count(), static_cast<Size>(1));

    // Adjacent (non-overlapping) map is fine.
    CHECK_TRUE(vmm.map(0x21000, PageSize, &b, 0, Protection::ReadWrite));
    CHECK_EQ(vmm.mapped_page_count(), static_cast<Size>(2));
}

TEST(VirtualMemory, RejectsMisalignmentAndBadInput) {
    PhysicalMemory store("store", PageSize);
    VirtualMemoryManager vmm;

    CHECK_FALSE(vmm.map(0x10001, PageSize, &store, 0, Protection::ReadWrite));  // base misaligned
    CHECK_FALSE(vmm.map(0x10000, PageSize, &store, 16, Protection::ReadWrite)); // offset misaligned
    CHECK_FALSE(vmm.map(0x10000, 100, &store, 0, Protection::ReadWrite)); // size not page multiple
    CHECK_FALSE(vmm.map(0x10000, 0, &store, 0, Protection::ReadWrite));   // zero size
    CHECK_FALSE(vmm.map(0x10000, PageSize, nullptr, 0, Protection::ReadWrite)); // null store
    CHECK_EQ(vmm.mapped_page_count(), static_cast<Size>(0));
}

TEST(VirtualMemory, RejectsMappingLargerThanStore) {
    PhysicalMemory store("tiny", PageSize);
    VirtualMemoryManager vmm;
    CHECK_FALSE(vmm.map(0x10000, 2 * PageSize, &store, 0, Protection::ReadWrite));
}

TEST(VirtualMemory, UnmapRequiresAllPagesMapped) {
    PhysicalMemory store("store", 2 * PageSize);
    VirtualMemoryManager vmm;
    REQUIRE_TRUE(vmm.map(0x30000, 2 * PageSize, &store, 0, Protection::ReadWrite));

    CHECK_FALSE(vmm.unmap(0x40000, PageSize)); // entirely unmapped range
    CHECK_TRUE(vmm.unmap(0x30000, PageSize));  // sub-range OK when fully mapped
    CHECK_EQ(vmm.mapped_page_count(), static_cast<Size>(1));

    CHECK_FALSE(vmm.unmap(0x30000, PageSize));     // already unmapped
    CHECK_FALSE(vmm.unmap(0x30000, 2 * PageSize)); // now only partial
}

TEST(VirtualMemory, ProtectUpdatesTranslations) {
    PhysicalMemory store("store", PageSize);
    VirtualMemoryManager vmm;
    REQUIRE_TRUE(vmm.map(0x40000, PageSize, &store, 0, Protection::ReadWrite));
    CHECK_TRUE(can_write(vmm.translate(0x40000).protection));

    REQUIRE_TRUE(vmm.protect(0x40000, PageSize, Protection::Read));
    const Protection p = vmm.translate(0x40000 + PageSize - 1).protection;
    CHECK_TRUE(can_read(p));
    CHECK_FALSE(can_write(p));

    CHECK_FALSE(vmm.protect(0x50000, PageSize, Protection::Read)); // unmapped range
}

TEST(VirtualMemory, QueryReconstructsContiguousMapping) {
    // The store must span offset (1 page) + mapped size (3 pages) = 4 pages.
    PhysicalMemory store("store", 4 * PageSize);
    VirtualMemoryManager vmm;
    REQUIRE_TRUE(vmm.map(0x60000, 3 * PageSize, &store, PageSize, Protection::ReadExecute));

    Mapping m{};
    REQUIRE_TRUE(vmm.query(0x60000, 3 * PageSize, m));
    CHECK_EQ(m.base, static_cast<VAddr>(0x60000));
    CHECK_EQ(m.size, static_cast<Size>(3 * PageSize));
    CHECK_TRUE(m.memory == &store);
    CHECK_EQ(m.memory_offset, static_cast<PAddr>(PageSize));
    CHECK_TRUE(can_execute(m.protection));

    // A range spanning two distinct mappings must fail.
    PhysicalMemory other("other", PageSize);
    REQUIRE_TRUE(vmm.map(0x70000, PageSize, &other, 0, Protection::ReadWrite));
    CHECK_FALSE(vmm.query(0x60000, 4 * PageSize, m));
}

TEST(VirtualMemory, ForEachMappingGroupsContiguousPages) {
    PhysicalMemory a("a", 2 * PageSize);
    PhysicalMemory b("b", PageSize);
    VirtualMemoryManager vmm;
    REQUIRE_TRUE(vmm.map(0x80000, 2 * PageSize, &a, 0, Protection::ReadWrite));
    REQUIRE_TRUE(vmm.map(0x90000, PageSize, &b, 0, Protection::None));

    std::vector<Mapping> found;
    vmm.for_each_mapping([&found](const Mapping &m) { found.push_back(m); });

    // Distinct stores never coalesce, even when their guest ranges touch.
    REQUIRE_EQ(found.size(), static_cast<size_t>(2));
    CHECK_TRUE(found[0].memory == &a);
    CHECK_EQ(found[0].base, static_cast<VAddr>(0x80000));
    CHECK_EQ(found[0].size, static_cast<Size>(2 * PageSize));
    CHECK_TRUE(found[1].memory == &b);
    CHECK_EQ(found[1].base, static_cast<VAddr>(0x90000));
    CHECK_EQ(found[1].size, static_cast<Size>(PageSize));
}

TEST(VirtualMemory, NonDefaultPageSize) {
    PhysicalMemory store("store", 4096);
    VirtualMemoryManager vmm(1024);
    CHECK_TRUE(vmm.map(0x10000, 2048, &store, 0, Protection::ReadWrite));
    CHECK_EQ(vmm.mapped_page_count(), static_cast<Size>(2));
    CHECK_EQ(vmm.translate(0x10400).offset, static_cast<PAddr>(1024));
}