// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/hle/hle.h"

#include "ps5emu/core/log.h"

#include <algorithm>

namespace ps5emu::core::hle {

bool HleRegistry::register_library(std::unique_ptr<IHleLibrary> library) {
    if (library == nullptr) {
        LOG_ERROR << "register_library called with null library";
        return false;
    }
    if (find(library->name()) != nullptr) {
        LOG_ERROR << "HLE library '" << library->name() << "' is already registered";
        return false;
    }
    LOG_INFO << "registered HLE library '" << library->name() << "' v" << library->version();
    libraries_.push_back(std::move(library));
    return true;
}

bool HleRegistry::initialize_all() {
    for (auto &library : libraries_) {
        LOG_INFO << "initializing HLE library '" << library->name() << "'";
        if (!library->initialize()) {
            LOG_ERROR << "HLE library '" << library->name() << "' failed to initialize";
            return false;
        }
    }
    return true;
}

void HleRegistry::shutdown_all() {
    for (auto it = libraries_.rbegin(); it != libraries_.rend(); ++it) {
        (*it)->shutdown();
    }
}

IHleLibrary *HleRegistry::find(std::string_view name) const {
    const auto it = std::find_if(
        libraries_.begin(), libraries_.end(),
        [name](const std::unique_ptr<IHleLibrary> &lib) { return lib->name() == name; });
    return it != libraries_.end() ? it->get() : nullptr;
}

std::vector<std::string_view> HleRegistry::names() const {
    std::vector<std::string_view> result;
    result.reserve(libraries_.size());
    for (const auto &library : libraries_) {
        result.push_back(library->name());
    }
    return result;
}

bool NullHleLibrary::initialize() {
    LOG_INFO << "null HLE library initialized (placeholder)";
    return true;
}

void NullHleLibrary::shutdown() {
    LOG_INFO << "null HLE library shut down";
}

} // namespace ps5emu::core::hle