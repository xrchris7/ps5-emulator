// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/hle/sce_modules.h"

#include "ps5emu/core/log.h"

namespace ps5emu::core::hle {

namespace {

// Diagnostic stub: accepts any arguments, returns 0. Real implementations
// replace these one symbol at a time (roadmap M4).
SceHostFn stub_zero() {
    return [](const u64 *, u32) -> u64 { return 0; };
}

// Placeholder with a documented constant: PS4/PS5 RTC ticks run at 1 GHz,
// so "resolution" answers 1,00,000,000. This is a stub value chosen to be
// plausible, not firmware-verified.
SceHostFn stub_tick_resolution() {
    return [](const u64 *, u32) -> u64 { return 1000000000ull; };
}

SceFunction make_function(const char *name, SceHostFn impl) {
    SceFunction function;
    function.name = name;
    function.nid = nid_of_symbol(name);
    function.impl = std::move(impl);
    return function;
}

} // namespace

u32 nid_of_symbol(std::string_view name) {
    // FNV-1a, 32-bit — deterministic, dependency-free, and documented as
    // our own stand-in (NOT a firmware NID; see header).
    u32 hash = 2166136261u;
    for (const char c : name) {
        hash ^= static_cast<u32>(static_cast<u8>(c));
        hash *= 16777619u;
    }
    return hash;
}

SceModule::SceModule(std::string module_name, std::vector<SceFunction> functions)
    : name_(std::move(module_name)), functions_(std::move(functions)) {}

const SceFunction *SceModule::find(std::string_view symbol) const {
    for (const SceFunction &function : functions_) {
        if (symbol == function.name) {
            return &function;
        }
    }
    return nullptr;
}

const SceFunction *SceModule::find_by_nid(u32 nid) const {
    for (const SceFunction &function : functions_) {
        if (function.nid == nid) {
            return &function;
        }
    }
    return nullptr;
}

Size register_default_sce_modules(HleRegistry &registry) {
    Size registered = 0;

    auto add = [&registry, &registered](SceModule module) {
        if (registry.register_library(std::make_unique<SceModule>(std::move(module)))) {
            ++registered;
        }
    };

    add(SceModule{"libkernel",
                  {make_function("sceKernelCreateThread", stub_zero()),
                   make_function("sceKernelStartThread", stub_zero()),
                   make_function("sceKernelWaitEventFlag", stub_zero()),
                   make_function("sceKernelExitProcess", stub_zero())}});

    add(SceModule{"libSceLibcInternal.sprx",
                  {make_function("malloc", stub_zero()), make_function("free", stub_zero()),
                   make_function("strcmp", stub_zero()), make_function("strcpy_s", stub_zero())}});

    // The GPU driver module is where the v0.3.0 command processor (see
    // ps5emu/gpu/gnm/command_processor.h) will ultimately hang its guest
    // entry points: submission, render-pass setup, and shader mapping.
    add(SceModule{"libSceGnmDriver.sprx",
                  {make_function("sceGnmSubmitCommandBuffers", stub_zero()),
                   make_function("sceGnmSetupRenderPass", stub_zero()),
                   make_function("sceGnmFlushCache", stub_zero())}});

    add(SceModule{
        "libScePad",
        {make_function("scePadInit", stub_zero()), make_function("scePadOpen", stub_zero()),
         make_function("scePadClose", stub_zero()), make_function("scePadReadState", stub_zero()),
         make_function("scePadSetLightBar", stub_zero())}});

    add(SceModule{"libSceAudioOut",
                  {make_function("sceAudioOutOpenPort", stub_zero()),
                   make_function("sceAudioOutOutput", stub_zero()),
                   make_function("sceAudioOutReleasePort", stub_zero())}});

    add(SceModule{"libSceRtcLib",
                  {make_function("sceRtcGetCurrentTick", stub_zero()),
                   make_function("sceRtcGetTickResolution", stub_tick_resolution())}});

    add(SceModule{"libSceDisplay",
                  {make_function("sceDisplayGetMode2D", stub_zero()),
                   make_function("sceDisplaySetMode2D", stub_zero())}});

    add(SceModule{"libSceSysmem",
                  {make_function("sceSysmemCpuAlloc", stub_zero()),
                   make_function("sceSysmemGpuAlloc", stub_zero())}});

    LOG_INFO << "registered " << registered << " default SCE HLE modules";
    return registered;
}

std::unique_ptr<HleRegistry> make_default_hle_registry() {
    auto registry = std::make_unique<HleRegistry>();
    if (register_default_sce_modules(*registry) == 0) {
        return nullptr;
    }
    return registry;
}

} // namespace ps5emu::core::hle