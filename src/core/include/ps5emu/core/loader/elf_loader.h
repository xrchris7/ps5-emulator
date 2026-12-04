// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minimal ELF64 loader for x86-64 executables.
//
// SCOPE (v0.2.0): validates the ELF header, loads PT_LOAD segments of an
// ET_EXEC image into an AddressSpace (zero-filling BSS tails), and exposes the
// entry point. Rejections with clear errors: relocations (ET_REL/ET_DYN),
// non-x86-64 machines, truncated images, out-of-bounds segments.
//
// Implemented clean-room from the publicly available ELF specification
// (toolchain interface standard); no proprietary material involved.
#pragma once

#include "ps5emu/core/memory/address_space.h"
#include "ps5emu/core/types.h"

#include <string>
#include <vector>

namespace ps5emu::core::loader {

struct LoadSegmentInfo {
    VAddr vaddr = 0;
    Size filesz = 0;
    Size memsz = 0;
    u32 flags = 0; // ELF p_flags (r/w/x bits)
};

struct LoadResult {
    bool ok = false;
    VAddr entry_point = 0;
    std::vector<LoadSegmentInfo> segments;
    std::string error; // human-readable reason when !ok
};

class ElfLoader {
public:
    // Loads an in-memory ELF image (exact file bytes) into `space`.
    LoadResult load_image(const u8 *image, Size size, AddressSpace &space);

    // Reads `path` fully, then delegates to load_image.
    LoadResult load_file(const std::string &path, AddressSpace &space);
};

} // namespace ps5emu::core::loader