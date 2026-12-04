<div align="center">

# 🎮 ps5-emulator

**An open-source PS5 emulation research platform — clean-room, original code only.**

[![CI](https://github.com/YOUR_USERNAME/ps5-emulator/actions/workflows/ci.yml/badge.svg)](https://github.com/YOUR_USERNAME/ps5-emulator/actions/workflows/ci.yml)
![License](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)
![C++](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)
![Status](https://img.shields.io/badge/status-v0.1.0%20foundation-orange.svg)
![Platforms](https://img.shields.io/badge/platforms-Linux%20%C2%B7%20Windows%20%C2%B7%20macOS-lightgrey.svg)

</div>

---

## ⚠️ Honest status — read this first

**No complete PS5 emulator exists anywhere.** Not in this repository, not on
any other. For scale: the PS3 emulator (RPCS3) has been in development since
2011 with hundreds of contributors and is *still* not fully compatible — and
PS5 is a much harder target (8× Zen 2 x86-64 cores, RDNA 2 graphics, a heavily
locked-down OS).

So this project makes a different promise: a **professionally engineered
foundation** you can trust and grow — tested subsystems instead of vaporwave,
documentation instead of folklore, CI instead of "works on my machine."

**No game boots yet — homebrew or retail.** Every claim below about what
"works" is enforced by the test suite and CI.

## What works today (v0.1.0)

| Component | Status | Details |
|---|---|---|
| Build system | ✅ working | CMake ≥ 3.16, C++20, Linux/macOS/Windows, warning-clean |
| Virtual memory subsystem | ✅ working + tested | page-granular mapping, protections, overlap/alignment enforcement |
| Physical memory + address space | ✅ working + tested | commit/release, bounds-checked typed access, dumps |
| Logging framework | ✅ working | leveled, timestamped, colored, thread-safe |
| HLE library framework | ✅ working + tested | registry, lifecycle, lookup — concrete libraries are roadmap |
| CPU scaffolding (Zen 2 / x86-64) | 📐 interfaces only | register model + micro-decoder (NOP/HLT/RET); JIT is roadmap M2 |
| GPU abstraction + Null backend | ✅ working | `IGpuDevice`, graceful degradation |
| **Vulkan backend (headless)** | ✅ **working + verified** | full pipeline, render, host readback, **pixel verification** |
| Audio / input | 📐 interfaces only | Null implementations; real backends are roadmap M1/M4 |
| Windowed presentation | 🚧 not started | roadmap M1 |
| Boot chain / games | 🚧 not started | roadmap M5 (v1.0 target: freely-licensed homebrew) |

## See it run

The headless demo builds a real Vulkan graphics pipeline, renders a
clear-color pass plus a triangle (geometry generated in the vertex shader —
no vertex buffer), copies the framebuffer to host memory, and **verifies the
pixels**. Here it is on Mesa's software Vulkan driver (lavapipe) — no GPU
required:

```console
$ ./build/bin/ps5emu --backend vulkan --frames 2 --verify
==============================================================
 ps5-emulator v0.1.0 — open PS5 emulation research platform
 unofficial project — not affiliated with Sony Interactive
 Entertainment. Contains no proprietary code or firmware.
==============================================================
[.. INFO ] selected GPU: llvmpipe (LLVM 19.1.7, 256 bits) | API 1.4.305 | driver 0.0.1 | cpu
[.. INFO ] vulkan backend ready: 512x512 | llvmpipe (LLVM 19.1.7, 256 bits) | ...
[.. INFO ] GPU backend 'vulkan' | driver: llvmpipe (LLVM 19.1.7, 256 bits) | ...
[.. INFO ] frame 1/2: frame 1: clear color + triangle color verified via GPU readback
[.. INFO ] frame 2/2: frame 2: clear color + triangle color verified via GPU readback
[.. INFO ] vulkan backend shut down after 2 frame(s)

Summary
-------
backend            : vulkan
driver             : llvmpipe (LLVM 19.1.7, 256 bits) | API 1.4.305 | driver 0.0.1 | cpu
frames rendered    : 2
pixel verification : PASS
overall            : OK
```

## Quick start

```bash
# Linux (Debian/Ubuntu) — Vulkan deps are optional but recommended:
sudo apt install -y cmake g++ libvulkan-dev mesa-vulkan-drivers

cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j"$(nproc)"

ctest --test-dir build --output-on-failure              # 25 unit tests
./build/bin/ps5emu --selftest                           # memory self-test
./build/bin/ps5emu --backend vulkan --frames 3 --verify # render demo
```

Windows/macOS instructions, options and troubleshooting:
**[docs/BUILDING.md](docs/BUILDING.md)**.

## Architecture at a glance

```mermaid
flowchart LR
    APP["ps5emu"] --> CORE["ps5emu_core<br/>memory · logging · CPU/HLE<br/>audio/input interfaces"]
    APP --> GPU["ps5emu_gpu<br/>IGpuDevice"]
    GPU --> VK["Vulkan backend<br/>(headless, verified)"]
    GPU --> NULL["Null backend"]
```

Full details, diagrams and design principles: **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)**.

## Roadmap

| Milestone | Goal | Status |
|---|---|---|
| **M0** | Foundation: memory, GPU abstraction, headless verified Vulkan, tests, CI, docs | ✅ **v0.1.0** |
| **M1** | Windowed presentation, input, basic audio | 🔜 next |
| **M2** | CPU: full x86-64 decode + interpreter (+ JIT research) | planned |
| **M3** | GPU: RDNA2-style command streams, descriptors, shader translation research | planned |
| **M4** | HLE libraries: kernel services, save data, controller | planned |
| **M5 / v1.0** | Boot chain: run a freely-licensed homebrew ELF end-to-end | target |

Honest milestones with acceptance criteria: **[docs/ROADMAP.md](docs/ROADMAP.md)**.

## Project layout

```
ps5-emulator/
├── src/core/     # memory subsystem, logging, CPU/HLE/audio/input interfaces
├── src/gpu/      # IGpuDevice + Vulkan backend (headless, pixel-verified) + Null backend
├── src/app/      # ps5emu executable (self-test + demo driver)
├── tests/        # zero-dependency harness + unit tests (ctest)
├── tools/        # shader toolchain (GLSL → SPIR-V → embedded header)
├── docs/         # architecture, roadmap, building guide
└── .github/      # CI matrix + issue/PR templates
```

## Contributing

Contributions are welcome — and the best starting points are written down:
see **[CONTRIBUTING.md](CONTRIBUTING.md)** (workflow, style, tests) and the
milestone checklists in **[docs/ROADMAP.md](docs/ROADMAP.md)**. The hard rule:
**clean-room only** — no proprietary code, firmware, BIOS images, or
copyrighted assets, ever.

## Legal

- This is an **unofficial** project. It is not affiliated with, endorsed by,
  or connected to Sony Interactive Entertainment Inc. "PS5" and "PlayStation"
  are trademarks of Sony Interactive Entertainment Inc., referenced here only
  to describe the emulation target.
- The repository contains **only original code**. No firmware, BIOS, keys, or
  copyrighted assets are included or distributed, and contributions with such
  material will be rejected.
- Emulation software itself is legal in most jurisdictions when developed via
  clean-room engineering; downloading or distributing console firmware or
  games you do not own is not. You are responsible for what you run.

## License

GPL-3.0-or-later — see [LICENSE](LICENSE).