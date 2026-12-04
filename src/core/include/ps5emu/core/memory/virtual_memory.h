// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Page-granular virtual memory manager: maps guest virtual address ranges onto
// offsets inside PhysicalMemory stores, enforces page alignment and
// non-overlap, and tracks per-page protections.
//
// Storage model: one std::map entry per mapped page (VAddr -> PageEntry).
// translate() is O(log n) and overlap checks are trivial. A production backend
// would replace this with a radix/jag table (see docs/ROADMAP.md, M2) — the
// public interface below is designed to survive that swap.
#pragma once

#include "ps5emu/core/memory/physical_memory.h"
#include "ps5emu/core/types.h"

#include <functional>
#include <map>

namespace ps5emu::core {

// Result of translating one guest address.
struct Translation {
    PhysicalMemory *memory = nullptr;
    PAddr offset = 0; // offset of the byte within the store
    Protection protection = Protection::None;

    [[nodiscard]] bool valid() const { return memory != nullptr; }
};

// A contiguous mapping as tracked by the manager.
struct Mapping {
    VAddr base = 0;
    Size size = 0;
    PhysicalMemory *memory = nullptr;
    PAddr memory_offset = 0; // offset of `base` within the store
    Protection protection = Protection::None;
};

class VirtualMemoryManager {
public:
    explicit VirtualMemoryManager(Size page_size = PageSize);

    // Maps [base, base + size) onto `memory` starting at `memory_offset`.
    // `base` and `memory_offset` must be page-aligned and `size` a multiple of
    // the page size. Fails (returns false, logs why) on misalignment, null
    // memory, zero size, or when any page in the range is already mapped.
    bool map(VAddr base, Size size, PhysicalMemory *memory, PAddr memory_offset,
             Protection protection);

    // Removes every page in [base, base + size). Fails if any page in the range
    // is not currently mapped.
    bool unmap(VAddr base, Size size);

    // Updates protections across [base, base + size). Fails if any page in the
    // range is not currently mapped.
    bool protect(VAddr base, Size size, Protection protection);

    // Translates a guest address to (store, offset, protection). Returns an
    // invalid Translation for unmapped addresses.
    [[nodiscard]] Translation translate(VAddr vaddr) const;

    // Reconstructs the single contiguous mapping covering [base, base + size)
    // (page-aligned range). Fails if the range is unmapped or spans more than
    // one mapping.
    [[nodiscard]] bool query(VAddr base, Size size, Mapping &out) const;

    [[nodiscard]] Size mapped_page_count() const { return mapped_pages_; }
    [[nodiscard]] Size page_size() const { return page_size_; }

    // Invokes `fn` for every distinct contiguous mapping (debug dumps/tests).
    void for_each_mapping(const std::function<void(const Mapping &)> &fn) const;

private:
    struct PageEntry {
        PhysicalMemory *memory = nullptr;
        PAddr offset = 0; // offset of THIS page within the store
        Protection protection = Protection::None;
    };

    // True when no page in [base, base + size) is mapped.
    [[nodiscard]] bool range_is_free(VAddr base, Size size) const;
    // Validates alignment/size preconditions; logs on failure.
    [[nodiscard]] bool validate_range(VAddr base, Size size) const;

    std::map<VAddr, PageEntry> pages_;
    Size page_size_ = PageSize;
    Size mapped_pages_ = 0;
};

} // namespace ps5emu::core