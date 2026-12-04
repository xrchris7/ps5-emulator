// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/gpu/null_device.h"

#include "ps5emu/core/log.h"

namespace ps5emu::gpu {

bool NullDevice::initialize(const GpuDeviceConfig &config) {
    width_ = config.width;
    height_ = config.height;
    LOG_INFO << "null GPU backend initialized (" << width_ << "x" << height_
             << ", pixel verification: " << (config.verify_pixels ? "n/a" : "n/a") << ")";
    return true;
}

bool NullDevice::render_frame(GpuFrameResult &result) {
    ++frames_;
    result.ok = true;
    result.pixel_verified = false; // no real framebuffer to verify
    result.message = "null backend: frame " + std::to_string(frames_) + " simulated";
    LOG_DEBUG << result.message;
    return true;
}

void NullDevice::shutdown() {
    LOG_INFO << "null GPU backend shut down after " << frames_ << " frame(s)";
}

} // namespace ps5emu::gpu