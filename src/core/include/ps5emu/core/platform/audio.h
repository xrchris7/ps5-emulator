// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Audio subsystem interface. Console-class audio (3D sound, object audio,
// hardware mixer) is complex; the skeleton defines the backend contract only.
#pragma once

#include "ps5emu/core/log.h"
#include "ps5emu/core/types.h"

#include <string_view>

namespace ps5emu::core::audio {

struct AudioConfig {
    u32 sample_rate = 48000;
    u32 channels = 2;
    u32 buffer_frames = 1024;
};

class IAudioBackend {
public:
    virtual ~IAudioBackend() = default;

    [[nodiscard]] virtual std::string_view name() const = 0;
    virtual bool initialize(const AudioConfig &config) = 0;

    // Renders `frames` interleaved frames into `out_interleaved`
    // (float samples, per-channel range [-1, 1]).
    virtual void render(float *out_interleaved, u32 frames) = 0;

    virtual void shutdown() = 0;
};

// Placeholder backend: produces silence, logs lifecycle events.
class NullAudioBackend final : public IAudioBackend {
public:
    [[nodiscard]] std::string_view name() const override { return "null"; }

    bool initialize(const AudioConfig &config) override {
        LOG_INFO << "null audio backend: " << config.sample_rate << " Hz, " << config.channels
                 << " ch, " << config.buffer_frames << " frames/buffer";
        return true;
    }

    void render(float *out_interleaved, u32 frames) override {
        for (u32 i = 0; i < frames; ++i) {
            *out_interleaved++ = 0.0f;
        }
    }

    void shutdown() override { LOG_INFO << "null audio backend shut down"; }
};

} // namespace ps5emu::core::audio