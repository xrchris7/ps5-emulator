// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/memory/address_space.h"

#include <sstream>

using namespace ps5emu::core;

namespace {
AddressSpace::CommitOptions make_options(const char *name, VAddr base, Size size,
                                         Protection protection = Protection::ReadWrite) {
    AddressSpace::CommitOptions options;
    options.name = name;
    options.base = base;
    options.size = size;
    options.protection = protection;
    return options;
}
} // namespace

TEST(AddressSpace, CommitWriteReadRoundtrip) {
    AddressSpace space;
    REQUIRE_TRUE(space.commit(make_options("main", 0x8000'0000, 4 * PageSize)));

    const u32 value = 0x1234'5678u;
    REQUIRE_TRUE(space.write<u32>(0x8000'0008, value));
    u32 out = 0;
    REQUIRE_TRUE(space.read<u32>(0x8000'0008, out));
    CHECK_EQ(out, value);

    CHECK_EQ(space.committed_bytes(), static_cast<Size>(4 * PageSize));
}

TEST(AddressSpace, RejectsUnalignedCommit) {
    AddressSpace space;
    CHECK_FALSE(space.commit(make_options("bad", 0x8000'0001, PageSize)));
    CHECK_EQ(space.committed_bytes(), static_cast<Size>(0));
}

TEST(AddressSpace, ReadUnmappedFails) {
    AddressSpace space;
    REQUIRE_TRUE(space.commit(make_options("main", 0x9000'0000, PageSize)));
    u64 out = 0xFF;
    CHECK_FALSE(space.read<u64>(0x9100'0000, out)); // nowhere near the commit
}

TEST(AddressSpace, ProtectionIsEnforced) {
    AddressSpace space;
    REQUIRE_TRUE(space.commit(make_options("ro", 0xA000'0000, PageSize, Protection::Read)));

    // Read-only region: writes are rejected...
    CHECK_FALSE(space.write<u64>(0xA000'0000, 42ull));

    // ...reads still work, and a committed region starts zero-filled.
    u64 out = 0x1234;
    CHECK_TRUE(space.read<u64>(0xA000'0000, out));
    CHECK_EQ(out, 0ull);
}

TEST(AddressSpace, ReleaseUnmapsRegion) {
    AddressSpace space;
    REQUIRE_TRUE(space.commit(make_options("tmp", 0xB000'0000, 2 * PageSize)));
    REQUIRE_TRUE(space.release(0xB000'0000, 2 * PageSize));

    CHECK_FALSE(space.translate(0xB000'0000).valid());
    CHECK_EQ(space.committed_bytes(), static_cast<Size>(0));
}

TEST(AddressSpace, DumpListsCommittedRegions) {
    AddressSpace space;
    REQUIRE_TRUE(space.commit(make_options("dumpme", 0xC000'0000, PageSize)));
    std::ostringstream os;
    space.dump(os);
    CHECK_TRUE(os.str().find("dumpme") != std::string::npos);
    CHECK_TRUE(os.str().find("region") != std::string::npos); // header row
}