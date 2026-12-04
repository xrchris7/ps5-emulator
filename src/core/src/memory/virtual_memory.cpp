// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/memory/virtual_memory.h"

#include "ps5emu/core/log.h"

#include <stdexcept>

namespace ps5emu::core {

namespace {
const char *protection_name(Protection p) {
    static thread_local char buffer[4];
    buffer[0] = can_read(p) ? 'r' : '-';
    buffer[1] = can_write(p) ? 'w' : '-';
    buffer[2] = can_execute(p) ? 'x' : '-';
    buffer[3] = '\0';
    return buffer;
}
} // namespace

VirtualMemoryManager::VirtualMemoryManager(Size page_size) : page_size_(page_size) {
    if (page_size == 0 || (page_size & (page_size - 1)) != 0) {
        throw std::invalid_argument("page size must be a power of two");
    }
}

bool VirtualMemoryManager::validate_range(VAddr base, Size size) const {
    if (size == 0) {
        LOG_ERROR << "map/unmap/protect with zero size";
        return false;
    }
    if (!is_page_aligned(base)) {
        LOG_ERROR << "range base 0x" << std::hex << base << std::dec << " is not page-aligned";
        return false;
    }
    if (size % page_size_ != 0) {
        LOG_ERROR << "range size " << size << " is not a multiple of page size " << page_size_;
        return false;
    }
    return true;
}

bool VirtualMemoryManager::range_is_free(VAddr base, Size size) const {
    const VAddr end = base + size; // callers validate no-overflow ranges in practice
    auto it = pages_.lower_bound(base);
    while (it != pages_.end() && it->first < end) {
        LOG_DEBUG << "range 0x" << std::hex << base << "-0x" << end << std::dec
                  << " overlaps existing page at 0x" << it->first;
        return false;
    }
    return true;
}

bool VirtualMemoryManager::map(VAddr base, Size size, PhysicalMemory *memory, PAddr memory_offset,
                               Protection protection) {
    if (memory == nullptr) {
        LOG_ERROR << "map with null backing store";
        return false;
    }
    if (!validate_range(base, size)) {
        return false;
    }
    if (!is_page_aligned(memory_offset)) {
        LOG_ERROR << "physical offset 0x" << std::hex << memory_offset << std::dec
                  << " is not page-aligned";
        return false;
    }
    if (!range_is_free(base, size)) {
        return false;
    }
    if (memory_offset + size > memory->size()) {
        LOG_ERROR << "mapping of " << size << " bytes does not fit in '" << memory->name()
                  << "' at offset 0x" << std::hex << memory_offset << std::dec;
        return false;
    }

    for (Size i = 0; i < size; i += page_size_) {
        pages_.emplace(base + i, PageEntry{memory, memory_offset + i, protection});
    }
    mapped_pages_ += size / page_size_;

    LOG_INFO << "mapped guest [0x" << std::hex << base << ", 0x" << (base + size) << std::dec
             << ") " << size << " bytes -> '" << memory->name() << "' @ 0x" << std::hex
             << memory_offset << std::dec << " prot=" << protection_name(protection);
    return true;
}

bool VirtualMemoryManager::unmap(VAddr base, Size size) {
    if (!validate_range(base, size)) {
        return false;
    }
    const Size pages = size / page_size_;
    Size found = 0;
    auto it = pages_.lower_bound(base);
    while (it != pages_.end() && it->first < base + size) {
        it = pages_.erase(it);
        ++found;
    }
    if (found != pages) {
        LOG_ERROR << "unmap of [0x" << std::hex << base << ", 0x" << (base + size) << std::dec
                  << ") covers " << pages << " pages but only " << found
                  << " were mapped; refusing to partially unmap";
        return false;
    }
    mapped_pages_ -= pages;
    LOG_INFO << "unmapped " << pages << " page(s) at guest 0x" << std::hex << base << std::dec;
    return true;
}

bool VirtualMemoryManager::protect(VAddr base, Size size, Protection protection) {
    if (!validate_range(base, size)) {
        return false;
    }
    auto it = pages_.lower_bound(base);
    Size found = 0;
    while (it != pages_.end() && it->first < base + size) {
        it->second.protection = protection;
        ++it;
        ++found;
    }
    if (found != size / page_size_) {
        LOG_ERROR << "protect of [0x" << std::hex << base << ", 0x" << (base + size) << std::dec
                  << ") hit unmapped pages (" << found << " of " << size / page_size_ << ")";
        return false;
    }
    LOG_DEBUG << "protected [0x" << std::hex << base << ", 0x" << (base + size) << std::dec
              << ") as " << protection_name(protection);
    return true;
}

Translation VirtualMemoryManager::translate(VAddr vaddr) const {
    const VAddr page_base = vaddr & ~static_cast<VAddr>(page_size_ - 1);
    const auto it = pages_.find(page_base);
    if (it == pages_.end()) {
        return {}; // invalid translation
    }
    return Translation{it->second.memory, it->second.offset + (vaddr & (page_size_ - 1)),
                       it->second.protection};
}

bool VirtualMemoryManager::query(VAddr base, Size size, Mapping &out) const {
    if (!validate_range(base, size)) {
        return false;
    }
    const auto first = pages_.find(base);
    if (first == pages_.end()) {
        LOG_DEBUG << "query: no mapping at guest 0x" << std::hex << base << std::dec;
        return false;
    }

    PhysicalMemory *memory = first->second.memory;
    const PAddr memory_offset = first->second.offset;
    const Protection protection = first->second.protection;

    for (Size i = page_size_; i < size; i += page_size_) {
        const auto it = pages_.find(base + i);
        if (it == pages_.end() || it->second.memory != memory ||
            it->second.offset != memory_offset + i || it->second.protection != protection) {
            LOG_DEBUG << "query: range [0x" << std::hex << base << ", 0x" << (base + size)
                      << std::dec << ") is not one contiguous mapping";
            return false;
        }
    }

    out = Mapping{base, size, memory, memory_offset, protection};
    return true;
}

void VirtualMemoryManager::for_each_mapping(const std::function<void(const Mapping &)> &fn) const {
    Mapping current{};
    bool open = false;

    for (auto it = pages_.begin(); it != pages_.end(); ++it) {
        const bool contiguous = open && it->first == current.base + current.size &&
                                it->second.memory == current.memory &&
                                it->second.offset == current.memory_offset + current.size &&
                                it->second.protection == current.protection;
        if (!contiguous) {
            if (open) {
                fn(current);
            }
            current = Mapping{it->first, page_size_, it->second.memory, it->second.offset,
                              it->second.protection};
            open = true;
        } else {
            current.size += page_size_;
        }
    }
    if (open) {
        fn(current);
    }
}

} // namespace ps5emu::core