// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/input/dualsense.h"

using namespace ps5emu::core;
using namespace ps5emu::core::input;

TEST(DualSense, DefaultsAreZeroedAndDisconnected) {
    DualSenseState ds;
    CHECK_FALSE(ds.pad.connected);
    CHECK_FALSE(ds.any_button());
    CHECK_EQ(ds.battery_percent, u16{0});
    CHECK_FALSE(ds.usb_charging);
    CHECK_EQ(ds.light_bar_rgb, 0u);
    CHECK_FALSE(ds.left_trigger.enabled);
    CHECK_FALSE(ds.right_trigger.enabled);
    CHECK_EQ(ds.right_trigger.motor_end, u8{255});
    CHECK_FALSE(ds.mic_mute_led);
    CHECK_EQ(ds.imu.gyro_pitch, 0.0f);
    CHECK_FALSE(ds.touch.active);
}

TEST(DualSense, LightBarPacksRgbBytes) {
    DualSenseState ds;
    ds.set_light_bar(0x12, 0x34, 0x56);
    CHECK_EQ(ds.light_bar_rgb, 0x123456u);
    ds.set_light_bar(0xFF, 0x00, 0xAB);
    CHECK_EQ(ds.light_bar_rgb, 0xFF00ABu);
}

TEST(DualSense, FromPadProjectsGenericStateAndDerivesFeatures) {
    PadState pad;
    pad.connected = true;
    pad.buttons = kL2 | kR2 | kMicMute | kCross;
    pad.left_x = 0.5f;

    const DualSenseState ds = from_pad(pad);

    CHECK_TRUE(ds.pad.connected);
    CHECK_TRUE(ds.any_button());
    CHECK_EQ(ds.pad.buttons, pad.buttons);
    CHECK_EQ(ds.pad.left_x, 0.5f);
    // Triggers pressed -> adaptive effects light up at full strength.
    CHECK_TRUE(ds.left_trigger.enabled);
    CHECK_EQ(ds.left_trigger.strength, u8{100});
    CHECK_TRUE(ds.right_trigger.enabled);
    // Mute button -> orange LED.
    CHECK_TRUE(ds.mic_mute_led);
    // Everything else stays at defaults until a provider fills it.
    CHECK_FALSE(ds.usb_charging);
    CHECK_EQ(ds.battery_percent, u16{0});
}

TEST(DualSense, FromPadWithoutTriggersLeavesEffectsDisabled) {
    PadState pad;
    pad.connected = true;
    pad.buttons = kTriangle | kOptions;

    const DualSenseState ds = from_pad(pad);

    CHECK_FALSE(ds.left_trigger.enabled);
    CHECK_FALSE(ds.right_trigger.enabled);
    CHECK_FALSE(ds.mic_mute_led);
}

TEST(DualSense, ImuAndTouchAndBatteryFieldsRoundtrip) {
    DualSenseState ds;
    ds.battery_percent = 87;
    ds.usb_charging = true;
    ds.imu.gyro_yaw = -12.5f;
    ds.imu.accel_z = 1.0f;
    ds.touch.active = true;
    ds.touch.x = 640;
    ds.touch.y = 180;
    ds.headphone_gain = 60;

    CHECK_EQ(ds.battery_percent, u16{87});
    CHECK_TRUE(ds.usb_charging);
    CHECK_EQ(ds.imu.gyro_yaw, -12.5f);
    CHECK_EQ(ds.imu.accel_z, 1.0f);
    CHECK_TRUE(ds.touch.active);
    CHECK_EQ(ds.touch.x, u16{640});
    CHECK_EQ(ds.touch.y, u16{180});
    CHECK_EQ(ds.headphone_gain, u8{60});
}