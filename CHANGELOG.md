# Changelog

All notable changes to this project are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project adheres to [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-12-04

### Added

- **Build system**: CMake (≥ 3.16) + CMakePresets, C++20, warning-clean builds
  (`-Wall -Wextra -Wpedantic`) on GCC/Clang/MSVC; graceful degradation when no
  Vulkan SDK is present.
- **Memory subsystem** (fully unit tested):
  - `PhysicalMemory` — named host backing stores with bounds-checked typed
    access.
  - `VirtualMemoryManager` — page-granular mapping table with alignment and
    overlap enforcement, per-page protections, O(log n) translation, mapping
    queries and iteration.
  - `AddressSpace` — commit/release/checked read-write API with protection
    enforcement and region dumps.
- **Logging framework** — leveled streaming logger with timestamps, source
  locations and colors.
- **CPU scaffolding** — Zen 2 (x86-64) `CpuConfig`/`CoreState` register model,
  `ICpu` contract, and a micro `X86Decoder` (NOP/HLT/RET) with tests.
- **HLE framework** — `IHleLibrary` lifecycle + `HleRegistry` (registration,
  ordered init/shutdown, lookup) with tests.
- **Audio/input interfaces** — `IAudioBackend`, `IInputProvider` and Null
  implementations.
- **GPU subsystem**:
  - `IGpuDevice` backend abstraction + factory with automatic Null fallback.
  - Headless **Vulkan backend**: instance → device pick → offscreen render
    pass → embedded-SPIR-V triangle pipeline → host transfer → **pixel
    readback verification** (works on real GPUs and Mesa lavapipe).
  - Shader toolchain: `tools/gen_shaders.sh` + `tools/spv_to_header.py`
    generate the committed embedded SPIR-V header.
- **Application**: `ps5emu` executable with `--selftest`, `--backend`,
  `--frames`, `--verify` and summary reporting.
- **Tests**: zero-dependency harness + 25 unit cases across memory, HLE, CPU
  scaffolding and Vulkan integration; wired into ctest.
- **CI**: GitHub Actions — clang-format enforcement, Linux (build + tests +
  lavapipe-rendered Vulkan verification), Windows (MSVC), macOS (Clang).
- **Docs**: README, `docs/ARCHITECTURE.md` (with diagrams), `docs/ROADMAP.md`
  (M0–M5 with acceptance criteria), `docs/BUILDING.md`, `CONTRIBUTING.md`,
  issue/PR templates, Contributor Covenant, GPL-3.0 license.

[Unreleased]: https://github.com/YOUR_USERNAME/ps5-emulator/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/YOUR_USERNAME/ps5-emulator/releases/tag/v0.1.0