// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Concrete PS4/PS5-style system modules built on the generic HleRegistry
// (ps5emu/core/hle/hle.h).
//
// Design source: how shipping console emulators deliver compatibility.
// shadPS4, for example, registers C++ reimplementations of PS4 system
// libraries by symbol name and NID hash in a symbols resolver populated at
// startup (Libraries::InitHLELibs, src/core/libraries/libs.cpp), and its
// linker patches guest import jump tables to the host implementations using
// the PS4_SYSV_ABI convention. This header provides the same seam for
// ps5-emulator: named guest modules ("libSceGnmDriver.sprx", "libScePad",
// ...) each exporting a table of HLE functions with host-side
// implementations. See docs/RESEARCH.md section 4.
//
// Every implementation registered here is a DIAGNOSTIC STUB: it accepts
// guest arguments and returns a fixed value (0, except documented cases).
// Replacing a stub with a real implementation is per-symbol work tracked in
// docs/ROADMAP.md (M4). Clean-room note: module and symbol names are
// representative examples drawn from public community documentation of
// dumped firmware; they are NOT an exhaustive or authoritative list, and no
// proprietary SDK code or headers were used.
#pragma once

#include "ps5emu/core/hle/hle.h"
#include "ps5emu/core/types.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ps5emu::core::hle {

// Host-side implementation of one HLE'd guest function. Receives guest
// arguments as 64-bit words (SysV-style order: rdi, rsi, rdx, rcx, r8, r9),
// returns the guest return value (rax convention). `args` points to at most
// six slots; `count` is how many are valid.
using SceHostFn = std::function<u64(const u64 *args, u32 count)>;

// NID-style symbol hash (FNV-1a, 32-bit) computed over the symbol name.
// IMPORTANT: real firmware NIDs are Sony-assigned hashes; this is our own
// deterministic stand-in enabling hash-based table resolution (roadmap M4).
// It is NOT a firmware NID and must never be described as one.
[[nodiscard]] u32 nid_of_symbol(std::string_view name);

struct SceFunction {
    std::string name; // guest symbol, e.g. "sceGnmSubmitCommandBuffers"
    u32 nid = 0;      // NID-style hash of the symbol (nid_of_symbol)
    SceHostFn impl;   // host implementation (stub until roadmap M4)
};

// One guest-visible system module. Registers into an HleRegistry under its
// module name so the generic registry lifecycle (initialize/shutdown, in
// order) applies to it like any other library.
class SceModule final : public IHleLibrary {
public:
    SceModule(std::string module_name, std::vector<SceFunction> functions);

    [[nodiscard]] std::string_view name() const override { return name_; }
    [[nodiscard]] std::string_view version() const override { return version_; }

    // Symbol lookup, mirroring the linker's import-fixup step. Returns
    // nullptr for unknown symbols.
    [[nodiscard]] const SceFunction *find(std::string_view symbol) const;

    // Hash-based lookup, mirroring shadPS4's NID resolution path. Returns
    // nullptr for unknown hashes.
    [[nodiscard]] const SceFunction *find_by_nid(u32 nid) const;

    [[nodiscard]] const std::vector<SceFunction> &functions() const { return functions_; }

private:
    std::string name_;
    std::string version_ = "0.1.0-stub";
    std::vector<SceFunction> functions_;
};

// Registers the default module set every console game expects to find:
// kernel, libc, GPU driver, pad, audio output, RTC, display, sysmem.
// Returns the number of modules successfully registered (0 when every
// registration failed, e.g. duplicate names in an already-populated
// registry).
Size register_default_sce_modules(HleRegistry &registry);

// Convenience: a registry preloaded with the default module set. Returns
// nullptr only if allocation fails.
[[nodiscard]] std::unique_ptr<HleRegistry> make_default_hle_registry();

} // namespace ps5emu::core::hle