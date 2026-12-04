// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/gpu/gpu_device.h"

#include "ps5emu/core/log.h"
#include "ps5emu/gpu/null_device.h"

#ifdef PS5EMU_ENABLE_VULKAN
#include "ps5emu/gpu/vulkan/vulkan_device.h"
#endif

namespace ps5emu::gpu {

std::unique_ptr<IGpuDevice> create_gpu_device(std::string_view backend,
                                              const GpuDeviceConfig &config) {
    if (backend == "vulkan") {
#ifdef PS5EMU_ENABLE_VULKAN
        auto device = std::make_unique<vulkan::VulkanDevice>();
        if (device->initialize(config)) {
            return device;
        }
        LOG_WARN << "Vulkan backend failed to initialize; degrading to null backend";
#else
        LOG_WARN << "Vulkan backend not compiled in; using null backend";
#endif
    } else if (backend != "null") {
        LOG_WARN << "unknown GPU backend '" << backend << "'; using null backend";
    }

    auto device = std::make_unique<NullDevice>();
    device->initialize(config);
    return device;
}

} // namespace ps5emu::gpu