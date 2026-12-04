// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Headless Vulkan backend.
//
// Brings up a complete graphics pipeline — instance, device, offscreen color
// image, render pass, triangle pipeline, host transfer and pixel verification —
// without any window system. This is the seed of the real GPU backend: the
// same objects (queues, command buffers, pipelines) will later consume
// emulated RDNA2-style command streams (see docs/ARCHITECTURE.md).
#pragma once

#include "ps5emu/gpu/gpu_device.h"
#include <vulkan/vulkan.h>

#include <string>

namespace ps5emu::gpu::vulkan {

using core::Size;
using core::u32;
using core::u8;

class VulkanDevice final : public IGpuDevice {
public:
    VulkanDevice() = default;
    ~VulkanDevice() override;

    VulkanDevice(const VulkanDevice &) = delete;
    VulkanDevice &operator=(const VulkanDevice &) = delete;

    [[nodiscard]] std::string_view backend_name() const override { return "vulkan"; }
    [[nodiscard]] std::string driver_info() const override { return driver_info_; }

    bool initialize(const GpuDeviceConfig &config) override;
    bool render_frame(GpuFrameResult &result) override;
    void shutdown() override;
    [[nodiscard]] bool supports_readback() const override { return true; }

private:
    bool create_instance(bool validation_layers);
    bool pick_physical_device();
    bool create_logical_device();
    bool create_command_pool();
    bool create_color_image();
    bool create_staging_buffer();
    bool create_render_pass();
    bool create_pipeline();
    bool create_framebuffer();

    // Records + submits the demo frame (clear color pass + triangle draw +
    // transfer of the result into the staging buffer).
    bool submit_demo_frame();

    // Second half of create_logical_device (queue family already chosen).
    bool finalize_logical_device();

    [[nodiscard]] u32 find_memory_type(u32 type_filter, VkMemoryPropertyFlags properties);

    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    u32 queue_family_ = 0;

    VkCommandPool command_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer command_ = VK_NULL_HANDLE;

    VkImage color_image_ = VK_NULL_HANDLE;
    VkDeviceMemory color_memory_ = VK_NULL_HANDLE;
    VkImageView color_view_ = VK_NULL_HANDLE;

    VkBuffer staging_buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory_ = VK_NULL_HANDLE;
    Size staging_size_ = 0;

    VkRenderPass render_pass_ = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;

    GpuDeviceConfig config_{};
    std::string driver_info_;
    u32 frames_submitted_ = 0;
};

} // namespace ps5emu::gpu::vulkan