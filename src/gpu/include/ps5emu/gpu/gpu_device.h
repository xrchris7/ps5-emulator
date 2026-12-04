// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// GPU device abstraction.
//
// The emulator talks to a graphics API through IGpuDevice, so backends can be
// swapped (Vulkan today; D3D12/Metal later) and the headless Null backend can
// stand in on machines without a usable GPU stack.
#pragma once

#include "ps5emu/core/types.h"

#include <memory>
#include <string>
#include <string_view>

namespace ps5emu::gpu {

// Core value types, imported for convenience inside this namespace.
using core::Size;
using core::u32;

struct GpuDeviceConfig {
    u32 width = 512;
    u32 height = 512;
    // Read the rendered frame back to the host and verify the expected colors.
    bool verify_pixels = true;
    // Enable Vulkan validation layers when present (no-op on other backends).
    bool validation_layers = false;
};

struct GpuFrameResult {
    bool ok = false;
    // false when readback/verification is not possible for this backend.
    bool pixel_verified = false;
    std::string message;
};

// Colors of the built-in demo scene. The verification path checks the
// framebuffer against exactly these values (see vulkan_device.cpp).
inline constexpr float kClearColor[4] = {0.05f, 0.30f, 0.55f, 1.0f};
inline constexpr float kTriangleColor[4] = {0.95f, 0.25f, 0.35f, 1.0f};

class IGpuDevice {
public:
    virtual ~IGpuDevice() = default;

    [[nodiscard]] virtual std::string_view backend_name() const = 0;

    // Human-readable identification of the underlying driver/device,
    // e.g. "llvmpipe (LLVM 19, 256 bits)".
    [[nodiscard]] virtual std::string driver_info() const { return "unknown"; }

    virtual bool initialize(const GpuDeviceConfig &config) = 0;
    virtual bool render_frame(GpuFrameResult &result) = 0;
    virtual void shutdown() = 0;

    [[nodiscard]] virtual bool supports_readback() const { return false; }
};

// Factory: backend is "vulkan" or "null". The device is fully initialized on
// return. When built without the Vulkan backend (or when no usable Vulkan
// driver exists), "vulkan" degrades to "null" with a warning.
[[nodiscard]] std::unique_ptr<IGpuDevice> create_gpu_device(std::string_view backend,
                                                            const GpuDeviceConfig &config);

} // namespace ps5emu::gpu