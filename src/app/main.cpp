// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ps5-emulator — application entry point.
//
// v0.1.0 runs a headless "self demo": it exercises the memory subsystem and
// drives the GPU backend through a full render + readback verification pass.
// A windowed presentation layer is the next milestone (docs/ROADMAP.md, M1).
#include "ps5emu/core/log.h"
#include "ps5emu/core/memory/address_space.h"
#include "ps5emu/core/types.h"
#include "ps5emu/core/version.h"
#include "ps5emu/gpu/gpu_device.h"

#include <cstdlib>
#include <iostream>
#include <string>

using ps5emu::core::u32;
namespace gpu = ps5emu::gpu;

namespace {

void print_banner() {
    std::cout << "==============================================================\n"
              << " ps5-emulator v" << ps5emu::version_string
              << " — open PS5 emulation research platform\n"
              << " unofficial project — not affiliated with Sony Interactive\n"
              << " Entertainment. Contains no proprietary code or firmware.\n"
              << "==============================================================\n";
}

void print_usage(const char *program) {
    std::cout << "Usage: " << program << " [options]\n"
              << "\n"
              << "Options:\n"
              << "  --backend <vulkan|null>  GPU backend to use (default: vulkan,\n"
              << "                            degrades to null when unavailable)\n"
              << "  --frames <n>             Number of headless frames to render (default: 1)\n"
              << "  --verify                 Verify rendered pixels via GPU readback (default)\n"
              << "  --no-verify              Skip pixel verification\n"
              << "  --selftest               Run the core memory self-test and exit\n"
              << "  --version                Print version and exit\n"
              << "  -h, --help               Show this help\n";
}

// Exercises AddressSpace end-to-end: commit, cross-page write/read, protection
// enforcement, translation and release. No GPU required.
bool run_memory_selftest() {
    using namespace ps5emu::core;

    LOG_INFO << "--- memory self-test ---";
    AddressSpace space;

    AddressSpace::CommitOptions options;
    options.name = "selftest";
    options.base = 0x8000'0000;
    options.size = 2 * PageSize;
    options.protection = Protection::ReadWrite;
    if (!space.commit(options)) {
        LOG_ERROR << "self-test: commit failed";
        return false;
    }

    const u64 pattern = 0xDEADBEEFCAFEBABEull;
    if (!space.write<u64>(0x8000'0000, pattern)) {
        LOG_ERROR << "self-test: first write failed";
        return false;
    }
    // Deliberately unaligned, on the second page — exercises translation math.
    if (!space.write<u64>(0x8000'1010, pattern ^ 0xFFull)) {
        LOG_ERROR << "self-test: cross-page write failed";
        return false;
    }

    u64 readback = 0;
    if (!space.read<u64>(0x8000'0000, readback) || readback != pattern) {
        LOG_ERROR << "self-test: first read mismatch";
        return false;
    }
    if (!space.read<u64>(0x8000'1010, readback) || readback != (pattern ^ 0xFFull)) {
        LOG_ERROR << "self-test: cross-page read mismatch";
        return false;
    }

    // Protect the first page read-only; writes must now fail, reads still work.
    space.vmm().protect(0x8000'0000, PageSize, Protection::Read);
    const u32 low32 = static_cast<u32>(pattern & 0xFFFF'FFFFu);
    u32 value = 0xDEADu;
    if (space.write<u32>(0x8000'0000, value)) {
        LOG_ERROR << "self-test: write to read-only page was not blocked";
        return false;
    }
    if (!space.read<u32>(0x8000'0000, value) || value != low32) {
        LOG_ERROR << "self-test: read of read-only page failed";
        return false;
    }

    const Translation translation = space.translate(0x8000'1010);
    if (!translation.valid()) {
        LOG_ERROR << "self-test: translation failed";
        return false;
    }

    if (!space.release(0x8000'0000, options.size) || space.translate(0x8000'0000).valid()) {
        LOG_ERROR << "self-test: release failed";
        return false;
    }

    LOG_INFO << "--- memory self-test: PASS ---";
    return true;
}

} // namespace

int main(int argc, char **argv) {
    std::string backend = "vulkan";
    u32 frames = 1;
    bool verify = true;
    bool selftest = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_banner();
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--version") {
            std::cout << "ps5-emulator v" << ps5emu::version_string << "\n";
            return 0;
        } else if (arg == "--selftest") {
            selftest = true;
        } else if (arg == "--backend" && i + 1 < argc) {
            backend = argv[++i];
        } else if (arg == "--frames" && i + 1 < argc) {
            frames = static_cast<u32>(std::strtoul(argv[++i], nullptr, 10));
            if (frames == 0) {
                frames = 1;
            }
        } else if (arg == "--verify") {
            verify = true;
        } else if (arg == "--no-verify") {
            verify = false;
        } else {
            std::cerr << "unknown or incomplete argument: " << arg << "\n\n";
            print_usage(argv[0]);
            return 2;
        }
    }

    print_banner();
    std::cout.flush(); // keep banner ahead of stderr logs when redirected
    if (frames == 0) {
        frames = 1;
    }

    if (selftest) {
        const bool ok = run_memory_selftest();
        std::cout << "\nself-test: " << (ok ? "PASS" : "FAIL") << "\n";
        return ok ? 0 : 1;
    }

    gpu::GpuDeviceConfig config;
    config.width = 512;
    config.height = 512;
    config.verify_pixels = verify;
    config.validation_layers = false;

    const std::unique_ptr<gpu::IGpuDevice> device = gpu::create_gpu_device(backend, config);
    LOG_INFO << "GPU backend '" << device->backend_name()
             << "' | driver: " << device->driver_info();

    bool all_ok = true;
    bool verified_any = false;
    for (u32 frame = 1; frame <= frames; ++frame) {
        gpu::GpuFrameResult result;
        if (!device->render_frame(result)) {
            LOG_ERROR << "frame " << frame << " failed: " << result.message;
            all_ok = false;
            break;
        }
        if (result.pixel_verified) {
            verified_any = true;
        }
        LOG_INFO << "frame " << frame << "/" << frames << ": " << result.message;
        if (verify && device->supports_readback() && !result.pixel_verified) {
            all_ok = false;
        }
    }
    device->shutdown();

    const bool vulkan_active = device->backend_name() == "vulkan";
    std::cout << "\nSummary\n-------\n"
              << "backend            : " << device->backend_name() << "\n"
              << "driver             : " << device->driver_info() << "\n"
              << "frames rendered    : " << frames << "\n"
              << "pixel verification : "
              << (!verify ? "disabled"
                          : (vulkan_active ? (verified_any && all_ok ? "PASS" : "FAIL")
                                           : "unsupported (null backend)"))
              << "\n"
              << "overall            : " << (all_ok ? "OK" : "FAILED") << "\n";
    return all_ok ? 0 : 1;
}