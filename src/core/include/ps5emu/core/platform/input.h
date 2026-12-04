// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Input subsystem interface: controller state polling for emulated pads.
#pragma once

#include "ps5emu/core/log.h"
#include "ps5emu/core/types.h"

namespace ps5emu::core::input {

// A snapshot of one controller. Button semantics are defined together with the
// controller HLE library (roadmap M4); for now the mask is opaque.
struct PadState {
    u32 buttons = 0;
    float left_x = 0.0f;
    float left_y = 0.0f;
    float right_x = 0.0f;
    float right_y = 0.0f;
    bool connected = false;
};

class IInputProvider {
public:
    virtual ~IInputProvider() = default;

    // Fills `state` with the current pad snapshot. Returns false when no
    // provider could be opened.
    virtual bool poll(PadState &state) = 0;
    virtual void shutdown() {}
};

// Placeholder provider: reports "no pad connected".
class NullInputProvider final : public IInputProvider {
public:
    bool poll(PadState &state) override {
        state = PadState{};
        state.connected = false;
        return true;
    }
};

} // namespace ps5emu::core::input