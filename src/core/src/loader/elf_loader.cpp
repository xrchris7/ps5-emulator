// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/loader/elf_loader.h"

#include "ps5emu/core/log.h"

#include <cstring>
#include <fstream>

namespace ps5emu::core::loader {

namespace {

// ELF64 constants (public specification).
constexpr u8 kMagic[4] = {0x7F, 'E', 'L', 'F'};
constexpr u8 kElfClass64 = 2;
constexpr u8 kElfDataLittle = 1;
constexpr u8 kElfVersionCurrent = 1;
constexpr u16 kTypeExec = 2;
constexpr u16 kTypeRel = 1;
constexpr u16 kTypeDyn = 3;
constexpr u16 kMachineX8664 = 0x3E;
constexpr u32 kPhdrSize = 56;
constexpr u32 kPtLoad = 1;
constexpr Size kEhdrSize = 64;

// Little-endian field readers (host-endianness independent).
u16 read_le16(const u8 *p) {
    return static_cast<u16>(p[0] | (p[1] << 8));
}
u32 read_le32(const u8 *p) {
    return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) |
           (static_cast<u32>(p[3]) << 24);
}
u64 read_le64(const u8 *p) {
    u64 value = 0;
    for (int i = 7; i >= 0; --i) {
        value = (value << 8) | p[i];
    }
    return value;
}

Protection flags_to_protection(u32 p_flags) {
    Protection protection = Protection::None;
    if (p_flags & 0x4) {
        protection = protection | Protection::Read;
    }
    if (p_flags & 0x2) {
        protection = protection | Protection::Write;
    }
    if (p_flags & 0x1) {
        protection = protection | Protection::Execute;
    }
    return protection == Protection::None ? Protection::Read : protection;
}

} // namespace

LoadResult ElfLoader::load_image(const u8 *image, Size size, AddressSpace &space) {
    LoadResult result;

    if (image == nullptr || size < kEhdrSize) {
        result.error = "image is null or smaller than the 64-byte ELF header";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }
    if (std::memcmp(image, kMagic, 4) != 0) {
        result.error = "bad magic — not an ELF file";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }
    if (image[4] != kElfClass64) {
        result.error =
            "only ELFCLASS64 images are supported (got class " + std::to_string(image[4]) + ")";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }
    if (image[5] != kElfDataLittle || image[6] != kElfVersionCurrent) {
        result.error = "only little-endian, current-version ELF is supported";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }

    const u16 type = read_le16(image + 16);
    const u16 machine = read_le16(image + 18);
    const u64 entry = read_le64(image + 24);
    const u64 phoff = read_le64(image + 32);
    const u16 phentsize = read_le16(image + 54);
    const u16 phnum = read_le16(image + 56);

    if (type == kTypeRel) {
        result.error = "ET_REL (relocatable) images require relocation support (roadmap M5)";
    } else if (type == kTypeDyn) {
        result.error = "ET_DYN (PIE/shared) images are not supported yet";
    } else if (type != kTypeExec) {
        result.error = "unsupported ELF type " + std::to_string(type);
    } else if (machine != kMachineX8664) {
        result.error = "unsupported machine " + std::to_string(machine) + " (expected x86-64)";
    } else if (phentsize != kPhdrSize) {
        result.error = "unexpected program header size " + std::to_string(phentsize);
    }
    if (!result.error.empty()) {
        LOG_ERROR << "elf: " << result.error;
        return result;
    }
    if (phoff + static_cast<u64>(phnum) * kPhdrSize > size) {
        result.error = "program header table extends past end of image";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }

    Size loaded_segments = 0;
    for (u16 i = 0; i < phnum; ++i) {
        const u8 *phdr = image + phoff + static_cast<u64>(i) * kPhdrSize;
        const u32 p_type = read_le32(phdr);
        if (p_type != kPtLoad) {
            LOG_DEBUG << "elf: skipping non-PT_LOAD program header " << i << " (type " << p_type
                      << ")";
            continue;
        }
        const u32 p_flags = read_le32(phdr + 4);
        const u64 p_offset = read_le64(phdr + 8);
        const u64 p_vaddr = read_le64(phdr + 16);
        const u64 p_filesz = read_le64(phdr + 32);
        const u64 p_memsz = read_le64(phdr + 40);

        if (p_offset + p_filesz > size) {
            result.error = "segment " + std::to_string(i) + " file range exceeds image size";
            LOG_ERROR << "elf: " << result.error;
            return result;
        }
        if (p_memsz < p_filesz) {
            result.error = "segment " + std::to_string(i) + " has memsz < filesz";
            LOG_ERROR << "elf: " << result.error;
            return result;
        }
        if (p_memsz == 0) {
            continue; // nothing to map
        }

        // Commit a page-aligned region covering [vaddr, vaddr + memsz).
        const VAddr aligned_base = page_floor(p_vaddr);
        const Size aligned_size = static_cast<Size>(page_ceil(p_vaddr + p_memsz) - aligned_base);
        AddressSpace::CommitOptions options;
        options.name = "elf-seg-" + std::to_string(i);
        options.base = aligned_base;
        options.size = aligned_size;
        options.protection = flags_to_protection(p_flags);
        if (!space.commit(options)) {
            result.error = "failed to commit segment " + std::to_string(i) + " at guest 0x" +
                           std::to_string(aligned_base);
            LOG_ERROR << "elf: " << result.error;
            return result;
        }

        // Copy the file-backed part; the BSS tail stays zero (fresh store).
        const Translation base_translation = space.translate(aligned_base);
        const Size copy_offset = static_cast<Size>(p_vaddr - aligned_base);
        if (base_translation.valid() && p_filesz > 0) {
            std::memcpy(base_translation.memory->data() + base_translation.offset + copy_offset,
                        image + p_offset, p_filesz);
        }

        result.segments.push_back(LoadSegmentInfo{p_vaddr, p_filesz, p_memsz, p_flags});
        ++loaded_segments;
        LOG_INFO << "elf: loaded segment " << i << " vaddr=0x" << std::hex << p_vaddr
                 << " filesz=" << std::dec << p_filesz << " memsz=" << p_memsz;
    }

    if (loaded_segments == 0) {
        result.error = "image contains no PT_LOAD segments";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }

    result.ok = true;
    result.entry_point = entry;
    LOG_INFO << "elf: load complete — entry point 0x" << std::hex << entry << std::dec << ", "
             << loaded_segments << " segment(s)";
    return result;
}

LoadResult ElfLoader::load_file(const std::string &path, AddressSpace &space) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        LoadResult result;
        result.error = "cannot open '" + path + "'";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }
    const auto file_size = static_cast<Size>(file.tellg());
    file.seekg(0, std::ios::beg);

    std::vector<u8> image(file_size);
    if (file_size > 0 && !file.read(reinterpret_cast<char *>(image.data()),
                                    static_cast<std::streamsize>(file_size))) {
        LoadResult result;
        result.error = "short read on '" + path + "'";
        LOG_ERROR << "elf: " << result.error;
        return result;
    }
    return load_image(image.data(), file_size, space);
}

} // namespace ps5emu::core::loader