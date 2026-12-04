// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Headless placeholder backend: validates the app <-> GPU plumbing on machines
// without a usable Vulkan driver. Performs no GPU work; always succeeds.
#pragma once

#include "ps5emu/gpu/gpu_device.h"

namespace ps5emu::gpu {

class NullDevice final : public IGpuDevice {
public:
    [[nodiscard]] std::string_view backend_name() const override { return "null"; }
    [[nodiscard]] std::string driver_info() const override {
        return "software placeholder (no GPU work performed)";
    }

    bool initialize(const GpuDeviceConfig &config) override;
    bool render_frame(GpuFrameResult &result) override;
    void shutdown() override;

private:
    u32 width_ = 0;
    u32 height_ = 0;
    u32 frames_ = 0;
};

} // namespace ps5emu::gpu