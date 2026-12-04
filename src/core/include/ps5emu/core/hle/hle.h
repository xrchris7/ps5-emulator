// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// High-Level Emulation (HLE) framework.
//
// Console operating systems expose kernel libraries ("syscalls") to games. An
// emulator re-implements enough of those libraries in native code so guest
// software can run without the original firmware. This module provides the
// registry + lifecycle hooks; concrete libraries (kernel, renderer, audio,
// pad, ...) are roadmap milestones and must be clean-room implementations.
#pragma once

#include "ps5emu/core/types.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ps5emu::core::hle {

// One emulated OS library. Implementations are registered with HleRegistry and
// initialized in registration order.
class IHleLibrary {
public:
    virtual ~IHleLibrary() = default;

    [[nodiscard]] virtual std::string_view name() const = 0;
    [[nodiscard]] virtual std::string_view version() const { return "0.0.0"; }

    virtual bool initialize() { return true; }
    virtual void shutdown() {}
};

class HleRegistry {
public:
    HleRegistry() = default;

    HleRegistry(const HleRegistry &) = delete;
    HleRegistry &operator=(const HleRegistry &) = delete;

    // Takes ownership. Fails (and does not take ownership) when a library with
    // the same name is already registered.
    bool register_library(std::unique_ptr<IHleLibrary> library);

    // Initializes every registered library in registration order. Stops and
    // returns false if any library fails to initialize.
    bool initialize_all();

    // Shuts everything down in reverse registration order.
    void shutdown_all();

    [[nodiscard]] IHleLibrary *find(std::string_view name) const;
    [[nodiscard]] std::vector<std::string_view> names() const;
    [[nodiscard]] Size count() const { return libraries_.size(); }

private:
    std::vector<std::unique_ptr<IHleLibrary>> libraries_;
};

// Trivial implementation used by tests and as a template for real libraries.
class NullHleLibrary final : public IHleLibrary {
public:
    [[nodiscard]] std::string_view name() const override { return "null"; }
    bool initialize() override;
    void shutdown() override;
};

} // namespace ps5emu::core::hle