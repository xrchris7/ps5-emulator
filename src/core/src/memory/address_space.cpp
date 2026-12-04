// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/memory/address_space.h"

#include "ps5emu/core/log.h"

#include <iomanip>
#include <sstream>

namespace ps5emu::core {

AddressSpace::AddressSpace(Size page_size) : vmm_(page_size) {}

bool AddressSpace::commit(const CommitOptions &options) {
    if (options.size == 0) {
        LOG_ERROR << "commit of zero-size region '" << options.name << "'";
        return false;
    }

    // The backing store is allocated first, then mapped — if the map fails we
    // simply drop the store again.
    auto backing = std::make_unique<PhysicalMemory>(options.name.empty() ? "region" : options.name,
                                                    options.size);

    if (!vmm_.map(options.base, options.size, backing.get(), 0, options.protection)) {
        LOG_ERROR << "failed to map region '" << options.name << "' at guest 0x" << std::hex
                  << options.base << std::dec;
        return false;
    }

    commitments_.push_back(Commitment{options.name, options.base, options.size, options.protection,
                                      std::move(backing)});
    LOG_INFO << "committed '" << options.name << "' (" << options.size << " bytes) at guest 0x"
             << std::hex << options.base << std::dec;
    return true;
}

bool AddressSpace::release(VAddr base, Size size) {
    if (!vmm_.unmap(base, size)) {
        return false;
    }
    for (auto it = commitments_.begin(); it != commitments_.end(); ++it) {
        if (it->base == base && it->size == size) {
            LOG_INFO << "released '" << it->name << "'";
            commitments_.erase(it);
            return true;
        }
    }
    return true; // unmapped without a tracked commitment (e.g. manual vmm maps)
}

Size AddressSpace::committed_bytes() const {
    Size total = 0;
    for (const auto &c : commitments_) {
        total += c.size;
    }
    return total;
}

void AddressSpace::dump(std::ostream &os) const {
    os << std::left << std::setw(20) << "region" << std::setw(22) << "guest base" << std::setw(12)
       << "size" << std::setw(6) << "prot" << "\n";
    os << std::string(60, '-') << "\n";
    vmm_.for_each_mapping([&os](const Mapping &m) {
        os << std::left << std::setw(20) << (m.memory ? m.memory->name() : "?") << "0x" << std::hex
           << std::setw(18) << m.base << std::setw(12) << std::dec << m.size << std::setw(6)
           << (can_read(m.protection) ? "r" : "-") << (can_write(m.protection) ? "w" : "-")
           << (can_execute(m.protection) ? "x" : "-") << "\n";
    });
}

} // namespace ps5emu::core