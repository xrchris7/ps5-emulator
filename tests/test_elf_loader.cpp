// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/cpu/simple_cpu.h"
#include "ps5emu/core/loader/elf_loader.h"
#include "ps5emu/core/memory/address_space.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace ps5emu::core;

namespace {

void write_le16(std::vector<u8> &v, Size off, u16 value) {
    v[off] = static_cast<u8>(value);
    v[off + 1] = static_cast<u8>(value >> 8);
}
void write_le32(std::vector<u8> &v, Size off, u32 value) {
    for (int i = 0; i < 4; ++i) {
        v[off + i] = static_cast<u8>(value >> (8 * i));
    }
}
void write_le64(std::vector<u8> &v, Size off, u64 value) {
    for (int i = 0; i < 8; ++i) {
        v[off + i] = static_cast<u8>(value >> (8 * i));
    }
}

// Builds a minimal but valid ELF64 ET_EXEC image for x86-64: one PT_LOAD
// segment at `vaddr` carrying `program`, plus a 16-byte BSS tail.
std::vector<u8> build_test_elf(const std::vector<u8> &program, VAddr vaddr, u16 type = 2,
                               u16 machine = 0x3E) {
    constexpr Size kHeaderAndPhdr = 64 + 56;
    std::vector<u8> image(kHeaderAndPhdr + program.size(), 0);

    // e_ident
    image[0] = 0x7F;
    image[1] = 'E';
    image[2] = 'L';
    image[3] = 'F';
    image[4] = 2;                   // ELFCLASS64
    image[5] = 1;                   // little endian
    image[6] = 1;                   // version
    write_le16(image, 16, type);    // e_type
    write_le16(image, 18, machine); // e_machine
    write_le32(image, 20, 1);       // e_version
    write_le64(image, 24, vaddr);   // e_entry
    write_le64(image, 32, 64);      // e_phoff
    write_le16(image, 54, 56);      // e_phentsize
    write_le16(image, 56, 1);       // e_phnum

    // Program header: PT_LOAD, RWX, file data at 120.
    const Size phdr = 64;
    write_le32(image, phdr + 0, 1);                    // p_type = PT_LOAD
    write_le32(image, phdr + 4, 7);                    // p_flags = RWX
    write_le64(image, phdr + 8, kHeaderAndPhdr);       // p_offset
    write_le64(image, phdr + 16, vaddr);               // p_vaddr
    write_le64(image, phdr + 24, vaddr);               // p_paddr
    write_le64(image, phdr + 32, program.size());      // p_filesz
    write_le64(image, phdr + 40, program.size() + 16); // p_memsz (BSS tail)
    write_le64(image, phdr + 48, 0x1000);              // p_align

    std::memcpy(image.data() + kHeaderAndPhdr, program.data(), program.size());
    return image;
}

// A tiny "exit with 7 in rax" program: mov eax, 7; hlt.
const std::vector<u8> kTinyProgram = {0xB8, 0x07, 0x00, 0x00, 0x00, 0xF4};

} // namespace

TEST(ElfLoader, LoadsValidExecAndRunsIt) {
    const VAddr vaddr = 0x8100'0000;
    const auto image = build_test_elf(kTinyProgram, vaddr);

    AddressSpace space;
    loader::ElfLoader loader;
    const loader::LoadResult result = loader.load_image(image.data(), image.size(), space);

    REQUIRE_TRUE(result.ok);
    CHECK_TRUE(result.error.empty());
    CHECK_EQ(result.entry_point, vaddr);
    REQUIRE_EQ(result.segments.size(), static_cast<size_t>(1));
    CHECK_EQ(result.segments[0].vaddr, vaddr);
    CHECK_EQ(result.segments[0].filesz, kTinyProgram.size());
    CHECK_EQ(result.segments[0].memsz, kTinyProgram.size() + 16);

    // Segment content really landed in guest memory...
    u8 first_byte = 0;
    REQUIRE_TRUE(space.read<u8>(vaddr, first_byte));
    CHECK_EQ(static_cast<int>(first_byte), 0xB8);

    // ...and the BSS tail is zero-filled.
    u64 bss = 0xAAAA;
    CHECK_TRUE(space.read<u64>(vaddr + kTinyProgram.size(), bss));
    CHECK_EQ(bss, 0ull);

    // ...and the loaded program executes on the interpreter.
    cpu::SimpleCpu cpu(space);
    cpu::CpuConfig config;
    config.entry_point = result.entry_point;
    REQUIRE_TRUE(cpu.initialize(config));
    cpu::CoreState state{};
    state.rip = result.entry_point;
    cpu.step(state, 100);
    CHECK_TRUE(state.halted);
    CHECK_EQ(state.gpr[0], 7ull);
}

TEST(ElfLoader, RejectsBadMagic) {
    std::vector<u8> image(128, 0);
    AddressSpace space;
    loader::ElfLoader loader;
    const auto result = loader.load_image(image.data(), image.size(), space);
    CHECK_FALSE(result.ok);
    CHECK_TRUE(result.error.find("magic") != std::string::npos);
}

TEST(ElfLoader, RejectsTruncatedImage) {
    std::vector<u8> image(32, 0); // smaller than the ELF header
    AddressSpace space;
    loader::ElfLoader loader;
    CHECK_FALSE(loader.load_image(image.data(), image.size(), space).ok);
    CHECK_FALSE(loader.load_image(nullptr, 0, space).ok);
}

TEST(ElfLoader, RejectsWrongMachine) {
    const auto image = build_test_elf(kTinyProgram, 0x8100'0000, 2, 0x28); // EM_386-ish
    AddressSpace space;
    loader::ElfLoader loader;
    const auto result = loader.load_image(image.data(), image.size(), space);
    CHECK_FALSE(result.ok);
    CHECK_TRUE(result.error.find("machine") != std::string::npos);
}

TEST(ElfLoader, RejectsRelocatableImages) {
    const auto image = build_test_elf(kTinyProgram, 0x8100'0000, 1 /* ET_REL */);
    AddressSpace space;
    loader::ElfLoader loader;
    const auto result = loader.load_image(image.data(), image.size(), space);
    CHECK_FALSE(result.ok);
    CHECK_TRUE(result.error.find("relocation") != std::string::npos);
}

TEST(ElfLoader, RejectsOutOfBoundsSegment) {
    auto image = build_test_elf(kTinyProgram, 0x8100'0000);
    // Corrupt p_offset so the file range exceeds the image.
    write_le64(image, 64 + 8, 0xFFFFFFFFFFFFull);
    AddressSpace space;
    loader::ElfLoader loader;
    const auto result = loader.load_image(image.data(), image.size(), space);
    CHECK_FALSE(result.ok);
    CHECK_TRUE(result.error.find("exceeds") != std::string::npos);
}

TEST(ElfLoader, LoadsFromDisk) {
    const VAddr vaddr = 0x8200'0000;
    const auto image = build_test_elf(kTinyProgram, vaddr);

    const auto path = std::filesystem::temp_directory_path() / "ps5emu_test_binary.elf";
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char *>(image.data()),
                  static_cast<std::streamsize>(image.size()));
    }

    AddressSpace space;
    loader::ElfLoader loader;
    const auto result = loader.load_file(path.string(), space);
    CHECK_TRUE(result.ok);
    CHECK_EQ(result.entry_point, vaddr);

    std::filesystem::remove(path);

    // Missing file reports cleanly.
    CHECK_FALSE(loader.load_file("/nonexistent/path/binary.elf", space).ok);
}