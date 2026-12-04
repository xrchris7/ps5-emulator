// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// End-to-end Vulkan smoke test: builds a real pipeline, renders the demo
// frame and verifies the pixels via host readback. Compiled only when the
// Vulkan backend is available; skips gracefully when no usable driver exists.
#include "test_framework.h"

#include "ps5emu/gpu/gpu_device.h"

#include <iostream>
#include <string>

namespace gpu = ps5emu::gpu;

TEST(Vulkan, HeadlessRenderAndVerify) {
    gpu::GpuDeviceConfig config;
    config.width = 64;
    config.height = 64;
    config.verify_pixels = true;
    config.validation_layers = false;

    const auto device = gpu::create_gpu_device("vulkan", config);
    REQUIRE_TRUE(device != nullptr);

    if (device->backend_name() != "vulkan") {
        std::cout << "        (skipped: no usable Vulkan driver on this machine)\n";
        return;
    }

    std::cout << "        driver: " << device->driver_info() << "\n";

    gpu::GpuFrameResult result;
    REQUIRE_TRUE(device->render_frame(result));
    CHECK_TRUE(result.ok);
    CHECK_TRUE(result.pixel_verified);

    // A second frame must also work (command buffer reset path).
    gpu::GpuFrameResult second;
    REQUIRE_TRUE(device->render_frame(second));
    CHECK_TRUE(second.pixel_verified);

    device->shutdown();
}