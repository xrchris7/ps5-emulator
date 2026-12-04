# Changelog

All notable changes to this project are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project adheres to [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.2.0] - 2026-12-04

### Added

- **x86-64 interpreter** (`cpu::SimpleCpu`) behind the `ICpu` contract:
  - 20-opcode subset — NOP, HLT, PUSH/POP r64 (REX.B), MOV r64/r32 imm
    (REX.W), MOV r/m↔r (REX.W), ADD/SUB/XOR/CMP/INC (ModRM register form),
    JMP rel8/rel32, CALL rel32, RET, JZ/JNZ rel8.
  - REX prefix handling (W/R/X/B), ZF flag modeling, x86-64 register order
    (RSP = gpr[4]).
  - All guest instruction fetches and memory accesses flow through
    `AddressSpace`, so page protections and unmapped-memory faults are
    enforced; faults are recorded in `FaultInfo` and halt the core cleanly
    (never crash the host).
- **ELF64 loader** (`loader::ElfLoader`): validates ELF headers (magic,
  ELFCLASS64, little-endian, ET_EXEC, EM_X86_64), loads PT_LOAD segments into
  guest memory with ELF-flag-derived protections, zero-fills BSS tails, and
  exposes the entry point. Clear rejection of ET_REL/ET_DYN (relocations are
  roadmap), wrong machines, truncated images, out-of-bounds segments.
- **Input layer**: DualSense-style `PadButton` constants (original definitions),
  button group masks, radial stick `apply_deadzone` rescaling and
  `stick_moved` helpers.
- **Application modes**: `--run-demo` (two hand-assembled guest programs:
  arithmetic loop + call/ret through the guest stack, with register dumps),
  `--elf <file>` (load map) and `--elf <file> --run` (execute on the
  interpreter), `--max-instructions` execution cap.
- **Sanitizers**: `PS5EMU_ENABLE_SANITIZERS` CMake option (ASan + UBSan on
  GCC/Clang); full test suite verified clean under both.
- **Tests**: 20 new cases (interpreter semantics, faults, ELF validation and
  load-and-run integration, input math) — 45 total.

### Fixed

- `mov r64, imm` / `pop r64` register-index decoding (low 3 bits + REX.B,
  not the low nibble).
- Register dump display alignment; guest code regions now follow the
  real map-RW → write → protect-RX loader flow.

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

[Unreleased]: https://github.com/YOUR_USERNAME/ps5-emulator/compare/v0.2.0...HEAD
[0.2.0]: https://github.com/YOUR_USERNAME/ps5-emulator/releases/tag/v0.2.0
[0.1.0]: https://github.com/YOUR_USERNAME/ps5-emulator/releases/tag/v0.1.0