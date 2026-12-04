// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// High-level guest address space: owns committed PhysicalMemory stores, maps
// them into a VirtualMemoryManager, and provides checked read/write helpers
// that the CPU, GPU and HLE modules will build on.
#pragma once

#include "ps5emu/core/memory/virtual_memory.h"

#include <memory>
#include <ostream>
#include <string>
#include <vector>

namespace ps5emu::core {

class AddressSpace {
public:
    struct CommitOptions {
        std::string name;
        VAddr base = 0;
        Size size = 0;
        Protection protection = Protection::ReadWrite;
    };

    explicit AddressSpace(Size page_size = PageSize);

    AddressSpace(const AddressSpace &) = delete;
    AddressSpace &operator=(const AddressSpace &) = delete;

    // Creates a zero-filled backing store and maps it at [base, base + size).
    bool commit(const CommitOptions &options);

    // Unmaps and releases the region at [base, base + size).
    bool release(VAddr base, Size size);

    // Checked, translation-based accessors. Return false when unmapped,
    // wrongly protected, or out of the backing store.
    template <typename T> bool read(VAddr vaddr, T &out) const {
        const Translation t = vmm_.translate(vaddr);
        if (!t.valid() || !can_read(t.protection)) {
            return false;
        }
        if (t.offset + sizeof(T) > t.memory->size()) {
            return false;
        }
        std::memcpy(&out, t.memory->data() + t.offset, sizeof(T));
        return true;
    }

    template <typename T> bool write(VAddr vaddr, T value) {
        const Translation t = vmm_.translate(vaddr);
        if (!t.valid() || !can_write(t.protection)) {
            return false;
        }
        if (t.offset + sizeof(T) > t.memory->size()) {
            return false;
        }
        std::memcpy(t.memory->data() + t.offset, &value, sizeof(T));
        return true;
    }

    [[nodiscard]] Translation translate(VAddr vaddr) const { return vmm_.translate(vaddr); }

    [[nodiscard]] VirtualMemoryManager &vmm() { return vmm_; }
    [[nodiscard]] const VirtualMemoryManager &vmm() const { return vmm_; }

    [[nodiscard]] Size committed_bytes() const;

    // Human-readable table of committed regions (debugging/tests).
    void dump(std::ostream &os) const;

private:
    struct Commitment {
        std::string name;
        VAddr base = 0;
        Size size = 0;
        Protection protection = Protection::None;
        std::unique_ptr<PhysicalMemory> backing;
    };

    VirtualMemoryManager vmm_;
    std::vector<Commitment> commitments_;
};

} // namespace ps5emu::core