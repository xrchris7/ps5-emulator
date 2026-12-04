// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for the param.sfo parser and the VFS mount registry (M5 boot-chain
// substance). The SFO fixture follows the psdevwiki-documented layout:
// header + index table + NUL-terminated key table + data table.
#include "test_framework.h"

#include "ps5emu/core/loader/sfo.h"
#include "ps5emu/core/loader/vfs.h"

#include <filesystem>
#include <fstream>

using namespace ps5emu::core;

namespace {

void push_u16(std::vector<u8> &v, u16 x) {
    v.push_back(static_cast<u8>(x & 0xFF));
    v.push_back(static_cast<u8>((x >> 8) & 0xFF));
}

void push_u32(std::vector<u8> &v, u32 x) {
    for (int i = 0; i < 4; ++i) {
        v.push_back(static_cast<u8>((x >> (8 * i)) & 0xFF));
    }
}

void push_str(std::vector<u8> &v, const std::string &s) {
    v.insert(v.end(), s.begin(), s.end());
    v.push_back(0); // NUL terminator (strings count it in data_len)
}

// Builds a spec-conformant image with three entries:
//   TITLE_ID       utf8 "PS5EM00001" (8 chars + NUL = 9 bytes)
//   PARENTAL_LEVEL u32 5              (14 chars + NUL = 15 bytes)
//   SYSTEM_VER     utf8 "01.00"       (10 chars + NUL = 11 bytes)
// Key blob: 9 + 15 + 11 = 35 bytes, padded with 1 NUL to 36 so the data
// table starts 4-aligned (real SFOs align their tables).
// Data table: "PS5EM00001\0" (11) + 1 pad + u32 (4) + "01.00\0" (6) = 22.
std::vector<u8> build_sfo() {
    constexpr Size kHeader = 0x14;
    constexpr Size kKeyStart = kHeader + 3 * 0x10;        // 0x44 = 68
    constexpr Size kKeyBlobSize = 36;                     // 35 + 1 pad
    constexpr Size kDataStart = kKeyStart + kKeyBlobSize; // 0x68 = 104
    constexpr Size kDataSize = 22;                        // 11 + 1 + 4 + 6

    std::vector<u8> v;
    const u8 kMagicBytes[4] = {0x00, 'P', 'S', 'F'};
    v.insert(v.end(), kMagicBytes, kMagicBytes + 4);
    push_u32(v, 0x00000101); // version v1.01
    push_u32(v, static_cast<u32>(kKeyStart));
    push_u32(v, static_cast<u32>(kDataStart));
    push_u32(v, 3); // entries

    // index entries: key_offset, fmt, data_len, data_max_len, data_offset
    push_u16(v, 0);      // TITLE_ID @ key+0
    push_u16(v, 0x0204); // utf8 string
    push_u32(v, 11);     // "PS5EM00001" + NUL
    push_u32(v, 16);
    push_u32(v, 0);
    push_u16(v, 9);      // PARENTAL_LEVEL @ key+9
    push_u16(v, 0x0404); // u32 integer
    push_u32(v, 4);
    push_u32(v, 4);
    push_u32(v, 12); // 4-aligned
    push_u16(v, 24); // SYSTEM_VER @ key+24 (9 + 15)
    push_u16(v, 0x0204);
    push_u32(v, 6); // "01.00" + NUL
    push_u32(v, 8);
    push_u32(v, 16);

    // key table (35 bytes + 1 pad = 36)
    push_str(v, "TITLE_ID");       //  9 bytes @ key+0
    push_str(v, "PARENTAL_LEVEL"); // 15 bytes @ key+9
    push_str(v, "SYSTEM_VER");     // 11 bytes @ key+24
    v.push_back(0);                // pad to 36

    // data table (22 bytes)
    push_str(v, "PS5EM00001"); // 11 bytes @ data+0
    v.push_back(0);            // 1 byte pad -> u32 alignment
    push_u32(v, 5);            //  4 bytes @ data+12
    push_str(v, "01.00");      //  6 bytes @ data+16

    CHECK_EQ(v.size(), kDataStart + kDataSize);
    return v;
}

} // namespace

TEST(Sfo, ParsesSpecConformantImage) {
    const std::vector<u8> image = build_sfo();
    loader::Sfo sfo;
    std::string error;
    REQUIRE_TRUE(loader::Sfo::parse(image.data(), image.size(), sfo, error));
    if (!error.empty()) {
        std::cerr << "  parse error: " << error << "\n";
    }

    CHECK_EQ(sfo.version(), 0x00000101u);
    CHECK_EQ(sfo.entry_count(), Size{3});

    std::string title_id;
    CHECK_TRUE(sfo.get_string("TITLE_ID", title_id));
    CHECK_TRUE(title_id == "PS5EM00001");

    u32 parental = 0;
    CHECK_TRUE(sfo.get_u32("PARENTAL_LEVEL", parental));
    CHECK_EQ(parental, 5u);

    std::string system_ver;
    CHECK_TRUE(sfo.get_string("SYSTEM_VER", system_ver));
    CHECK_TRUE(system_ver == "01.00");

    CHECK_TRUE(sfo.find("TITLE_ID") != nullptr);
    CHECK_TRUE(sfo.find("NOPE") == nullptr);
    std::string missing;
    CHECK_FALSE(sfo.get_string("NOPE", missing));
    // Type confusion is rejected: a string key cannot be read as u32.
    CHECK_FALSE(sfo.get_u32("TITLE_ID", parental));
}

TEST(Sfo, RejectsMalformedImages) {
    loader::Sfo sfo;
    std::string error;

    // Too small for the header.
    const std::vector<u8> tiny = {1, 2, 3};
    CHECK_FALSE(loader::Sfo::parse(tiny.data(), tiny.size(), sfo, error));
    CHECK_FALSE(error.empty());

    // Bad magic.
    std::vector<u8> bad_magic = build_sfo();
    bad_magic[0] = 0xFF;
    CHECK_FALSE(loader::Sfo::parse(bad_magic.data(), bad_magic.size(), sfo, error));

    // Data offset pushed out of bounds (index entry 1, u32 at index+0x0C).
    std::vector<u8> oob = build_sfo();
    oob[0x14 + 0x10 + 0x0C] = 0xFF;
    oob[0x14 + 0x10 + 0x0D] = 0xFF;
    CHECK_FALSE(loader::Sfo::parse(oob.data(), oob.size(), sfo, error));

    // Key offset pushed out of bounds (index entry 1, u16 at index+0x00).
    std::vector<u8> bad_key = build_sfo();
    bad_key[0x14 + 0x10 + 0x00] = 0xFF;
    bad_key[0x14 + 0x10 + 0x01] = 0xFF;
    CHECK_FALSE(loader::Sfo::parse(bad_key.data(), bad_key.size(), sfo, error));

    // Null image is safe.
    CHECK_FALSE(loader::Sfo::parse(nullptr, 0x100, sfo, error));
}

TEST(Vfs, MountResolveAndReadWithTraversalProtection) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "ps5emu_vfs_test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "PS5EM00001");
    {
        std::ofstream file(root / "PS5EM00001" / "eboot.bin", std::ios::binary);
        const u8 payload[9] = {0x7F, 'E', 'L', 'F', 0x00, 0x01, 0x02, 0x03, 0x04};
        file.write(reinterpret_cast<const char *>(payload), sizeof(payload));
    }

    loader::VfsRegistry vfs;
    CHECK_TRUE(vfs.mount("/host-games/", root.string()));
    CHECK_FALSE(vfs.mount("/host-games/", root.string())); // duplicate prefix
    CHECK_FALSE(vfs.mount("bad-prefix", root.string()));   // no leading/trailing '/'
    CHECK_EQ(vfs.mount_count(), Size{1});

    std::string host_path;
    CHECK_TRUE(vfs.resolve("/host-games/PS5EM00001/eboot.bin", host_path));
    CHECK_TRUE(std::filesystem::exists(host_path));

    CHECK_TRUE(vfs.resolves("/host-games/PS5EM00001/eboot.bin"));
    CHECK_FALSE(vfs.resolves("/app0/system.txt"));                    // unmounted prefix
    CHECK_FALSE(vfs.resolve("/host-games/../etc/passwd", host_path)); // traversal
    CHECK_FALSE(vfs.resolve("/host-games/", host_path));              // mount root

    std::vector<u8> contents;
    CHECK_TRUE(vfs.read_file("/host-games/PS5EM00001/eboot.bin", contents));
    CHECK_EQ(contents.size(), Size{9});
    CHECK_TRUE(contents[0] == 0x7F && contents[1] == 'E');

    std::vector<u8> missing;
    CHECK_FALSE(vfs.read_file("/host-games/PS5EM00001/nope.bin", missing));

    std::filesystem::remove_all(root);
}

TEST(Vfs, LongestPrefixWins) {
    const std::filesystem::path base = std::filesystem::temp_directory_path() / "ps5emu_vfs_test2";
    const std::filesystem::path root_a = base / "a";
    const std::filesystem::path root_b = base / "b";
    std::filesystem::remove_all(base);
    std::filesystem::create_directories(root_a / "deep");
    std::filesystem::create_directories(root_b);

    loader::VfsRegistry vfs;
    CHECK_TRUE(vfs.mount("/host-games/", root_a.string()));
    CHECK_TRUE(vfs.mount("/host-games/deep/", root_b.string()));

    std::string host_path;
    // The deeper prefix wins: this resolves into root_b, NOT root_a/deep.
    CHECK_TRUE(vfs.resolve("/host-games/deep/x.bin", host_path));
    CHECK_TRUE(host_path == (root_b / "x.bin").string());

    // Paths that don't match the deeper prefix fall back to the shorter.
    CHECK_TRUE(vfs.resolve("/host-games/other.bin", host_path));
    CHECK_TRUE(host_path == (root_a / "other.bin").string());

    std::filesystem::remove_all(base);
}