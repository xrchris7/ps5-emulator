// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/input/buttons.h"

#include <cmath>

using namespace ps5emu::core::input;
using ps5emu::core::Size;
using ps5emu::core::u32;

TEST(Input, ButtonConstantsAreDistinctPowersOfTwo) {
    const u32 buttons[] = {
        kL3, kR3, kOptions, kCreate,   kDpadUp, kDpadRight, kDpadDown, kDpadLeft,      kL2,
        kR2, kL1, kR1,      kTriangle, kCircle, kCross,     kSquare,   kTouchpadClick, kMicMute};
    for (Size i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        for (Size j = i + 1; j < sizeof(buttons) / sizeof(buttons[0]); ++j) {
            CHECK_TRUE(buttons[i] != buttons[j]);
        }
        // Each constant is a single bit.
        CHECK_TRUE((buttons[i] & (buttons[i] - 1)) == 0);
        CHECK_TRUE(buttons[i] != 0);
    }
}

TEST(Input, ButtonGroupsCombineFlags) {
    CHECK_EQ(kFaceButtons, kTriangle | kCircle | kCross | kSquare);
    CHECK_TRUE((kDpad & kFaceButtons) == 0u); // groups do not overlap
    CHECK_TRUE((kShoulders & kDpad) == 0u);
}

TEST(Input, DeadzoneKillsNoiseAndRescales) {
    CHECK_EQ(apply_deadzone(0.0f), 0.0f);
    CHECK_EQ(apply_deadzone(0.05f), 0.0f);  // inside default 0.1 threshold
    CHECK_EQ(apply_deadzone(-0.09f), 0.0f); // negative side too
    CHECK_EQ(apply_deadzone(0.1f), 0.0f);   // boundary is inclusive

    // Just past the threshold: (0.55 - 0.1) / (1 - 0.1) = 0.5
    CHECK_TRUE(std::fabs(apply_deadzone(0.55f) - 0.5f) < 1e-4f);
    // Sign is preserved.
    CHECK_TRUE(std::fabs(apply_deadzone(-0.55f) + 0.5f) < 1e-4f);
    // Full deflection stays full.
    CHECK_TRUE(std::fabs(apply_deadzone(1.0f) - 1.0f) < 1e-4f);
    CHECK_TRUE(std::fabs(apply_deadzone(-1.0f) + 1.0f) < 1e-4f);
}

TEST(Input, StickMovedUsesRadialDistance) {
    CHECK_FALSE(stick_moved(0.0f, 0.0f));
    CHECK_FALSE(stick_moved(0.05f, 0.05f)); // ~0.07 < 0.1
    CHECK_TRUE(stick_moved(0.08f, 0.08f));  // ~0.113 > 0.1
    CHECK_TRUE(stick_moved(0.0f, 1.0f));
}