// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// DualSense-specific controller model.
//
// Design source: shadPS4's libScePad HLE covers button/stick state plus
// touchpad and motion sensing (docs/RESEARCH.md section 4); the DualSense
// adds adaptive triggers, a receiver-style light bar, battery reporting,
// and microphone state. This header models that full feature set on top of
// the generic PadState so the future pad HLE library (roadmap M4) has a
// concrete guest-visible structure to fill. Constants remain original to
// this project — no proprietary SDK material.
#pragma once

#include "ps5emu/core/input/buttons.h"
#include "ps5emu/core/platform/input.h"

namespace ps5emu::core::input {

// Inertial measurement unit sample (gyroscope deg/s, accelerometer in g).
struct ImuSample {
    float gyro_pitch = 0.0f;
    float gyro_yaw = 0.0f;
    float gyro_roll = 0.0f;
    float accel_x = 0.0f;
    float accel_y = 0.0f;
    float accel_z = 0.0f;
};

// One touchpad contact. Real hardware reports multiple simultaneous touches;
// the model keeps the first contact until multi-touch work lands.
struct TouchPoint {
    bool active = false;
    u16 x = 0;
    u16 y = 0;
};

// Simplified adaptive-trigger effect. The real DualSense trigger feedback
// has a richer motor/section model; this captures the on/off + intensity
// seam a pad HLE library exposes to guests.
struct AdaptiveTriggerEffect {
    bool enabled = false;
    u8 strength = 0;    // 0..100 effect intensity
    u8 motor_start = 0; // resistance onset position, 0..255
    u8 motor_end = 255; // resistance end position, 0..255
};

// Full DualSense snapshot: generic pad state plus everything the generic
// PadState does not carry.
struct DualSenseState {
    PadState pad;
    u16 battery_percent = 0; // 0..100
    bool usb_charging = false;
    ImuSample imu;
    TouchPoint touch;
    u32 light_bar_rgb = 0; // 0xRRGGBB; 0 = off
    AdaptiveTriggerEffect left_trigger;
    AdaptiveTriggerEffect right_trigger;
    bool mic_mute_led = false; // orange mute indicator lit
    u8 headphone_gain = 0;     // 0..100

    [[nodiscard]] bool any_button() const { return pad.buttons != 0; }

    void set_light_bar(u8 r, u8 g, u8 b) {
        light_bar_rgb =
            (static_cast<u32>(r) << 16) | (static_cast<u32>(g) << 8) | static_cast<u32>(b);
    }
};

// Projects a generic pad poll onto the DualSense model: buttons and sticks
// carry over; DualSense-specific fields derive where the generic mask
// implies them (triggers pressed -> adaptive effect active, mute button ->
// LED). Everything else stays at defaults until a real input provider
// fills it (roadmap M1 keyboard mapping, M4 pad HLE).
inline DualSenseState from_pad(const PadState &pad) {
    DualSenseState state;
    state.pad = pad;
    if ((pad.buttons & kMicMute) != 0) {
        state.mic_mute_led = true;
    }
    if ((pad.buttons & kL2) != 0) {
        state.left_trigger.enabled = true;
        state.left_trigger.strength = 100;
    }
    if ((pad.buttons & kR2) != 0) {
        state.right_trigger.enabled = true;
        state.right_trigger.strength = 100;
    }
    return state;
}

} // namespace ps5emu::core::input