// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Controller button constants and stick math.
//
// The bit layout follows a DualSense-style face/dpad arrangement so it maps
// cleanly onto the future controller HLE library (roadmap M4). These are
// original constants defined by this project — not copied from any proprietary
// SDK.
#pragma once

#include "ps5emu/core/types.h"

#include <cmath>

namespace ps5emu::core::input {

enum PadButton : u32 {
    kL3 = 1u << 0,      // left stick press
    kR3 = 1u << 1,      // right stick press
    kOptions = 1u << 2, // menu button
    kCreate = 1u << 3,  // view/create button
    kDpadUp = 1u << 4,
    kDpadRight = 1u << 5,
    kDpadDown = 1u << 6,
    kDpadLeft = 1u << 7,
    kL2 = 1u << 8,  // left trigger (digital representation)
    kR2 = 1u << 9,  // right trigger
    kL1 = 1u << 10, // left bumper
    kR1 = 1u << 11, // right bumper
    kTriangle = 1u << 12,
    kCircle = 1u << 13,
    kCross = 1u << 14,
    kSquare = 1u << 15,
    kTouchpadClick = 1u << 16,
    kMicMute = 1u << 17,
};

// Convenience groups.
inline constexpr u32 kFaceButtons = kTriangle | kCircle | kCross | kSquare;
inline constexpr u32 kDpad = kDpadUp | kDpadRight | kDpadDown | kDpadLeft;
inline constexpr u32 kShoulders = kL1 | kR1 | kL2 | kR2;

// Radial dead-zone for analog sticks: values within `threshold` map to zero,
// beyond it the axis is rescaled to keep the full [0, 1] output range and the
// original sign. This is the standard "rescale after dead-zone" behavior.
inline float apply_deadzone(float axis, float threshold = 0.1f) {
    const float magnitude = std::fabs(axis);
    if (magnitude <= threshold) {
        return 0.0f;
    }
    const float rescaled = (magnitude - threshold) / (1.0f - threshold);
    return axis < 0.0f ? -rescaled : rescaled;
}

// True when the stick vector (x, y) is outside the dead zone.
inline bool stick_moved(float x, float y, float threshold = 0.1f) {
    return std::sqrt(x * x + y * y) > threshold;
}

} // namespace ps5emu::core::input