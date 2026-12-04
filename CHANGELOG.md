# Changelog

All notable changes to this project are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project adheres to [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.5.0] - 2026-12-04

### Added

- **`param.sfo` parser** (`core::loader::Sfo`): bounds-checked parser for
  PlayStation title metadata, following the psdevwiki-documented binary
  layout (`\0PSF` magic, index/key/data tables, UTF-8 + u32 value types).
  Rejects bad magic, truncated images, out-of-bounds table offsets, and
  unterminated keys. Exposed via `ps5emu --sfo-info <file>`.
- **Virtual filesystem mount registry** (`core::loader::VfsRegistry`):
  guest-path → host-path mapping with longest-prefix mount resolution and
  `..`-traversal rejection — the seam a game-loader VFS will hang off in
  roadmap M5.
- Test suites for both (`tests/test_sfo_vfs.cpp`, 4 cases): spec-conformant
  SFO fixture built byte-by-byte in-test, malformed-image rejection,
  mount/resolve/read, traversal protection, longest-prefix precedence.

## [0.4.0] - 2026-12-04

### Added

- **CI-validated compatibility database** (`docs/compatibility/`): a
  structured, versioned record of per-title status — honestly
  `not-implemented` for every retail title today (nothing boots yet) —
  alongside cited, dated community reports for the wider PS5 emulation
  landscape (Astro Bot included, covering official KytyPS5 reports and
  community-fork results). Schema-validated by
  `tools/check_compatibility.py`; a dedicated CI job gates every push.
- **AGC packet naming**: command-processor packet types now mirror the real
  AGC/GNM PM4 family — `SET_CONTEXT_REG`, `SET_SH_REG`, RELEASE_MEM-style
  events, the `WRITE_DATA`/`COPY_DATA`/`DMA_DATA` data-move family, and
  `DISPATCH_INDIRECT` (rejected at parse until M3).
- **NID-style symbol resolution** (`hle::nid_of_symbol`,
  `SceModule::find_by_nid`): deterministic FNV-1a hashes over symbol names
  enable hash-based lookup like shadPS4's NID path. Documented as our own
  stand-in — NOT firmware NIDs.
- **`ps5emu --run-agc-demo`**: end-to-end guest command-ingestion demo — a
  synthetic AGC-style PM4 stream is parsed, dispatched through the command
  processor, decoded, and verified.

### Changed

- `ICommandSink::on_dma` renamed to `on_data_move` (AGC family naming);
  command-processor tests now cover both register-write families, the
  data-move family, and reserved-payload rejection.
- Test suite grown 65 → 66 cases (NID resolution).

## [0.3.0] - 2026-12-04

Research-driven release: the architecture is now grounded in a survey of how
shipping console emulators are actually built (see `docs/RESEARCH.md`).

### Added

- **Industry research document** (`docs/RESEARCH.md`): survey of RPCS3
  (PS3), shadPS4 (PS4), and the 2026 PS5 projects (KytyPS5, SharpEmu,
  Prosperity, AnyPS5, RPCSX, shadps5); what a real PS5 emulator stack
  requires (Zen 2 native execution, AGC/PM4 GPU commands, HLE'd system
  libraries, decrypted-dump content policy); gap analysis and the decisions
  this release adopts.
- **SCE HLE system modules** (`hle::SceModule`, `register_default_sce_modules`):
  8 representative PS4/PS5-style system libraries (libkernel,
  libSceLibcInternal, libSceGnmDriver, libScePad, libSceAudioOut,
  libSceRtcLib, libSceDisplay, libSceSysmem) with symbol tables and
  diagnostic stub implementations — modeled on shadPS4's InitHLELibs /
  SymbolsResolver design. Clean-room: representative public symbol names,
  no proprietary SDK material.
- **PM4-style command processor** (`gpu::CommandProcessor`): parses
  GNM/AGC-family command streams (16-byte slots, PM4-like header: 3-bit type
  + request count) and executes Draw / SetRegister / EventWrite / DmaData /
  UserMarker packets against an `ICommandSink`, with a register file and
  execution stats — the guest-command ingestion seam real console GPUs use.
- **DualSense controller model** (`input::DualSenseState`): battery, IMU,
  touchpad, light bar, adaptive-trigger effects, mic-mute LED, and headphone
  gain on top of the generic `PadState`, plus `from_pad()` projection.
- **x86-64 interpreter expansion**: ModRM memory operands (mod=0/1/2 with
  disp8/disp32 and RIP-relative addressing; SIB faults cleanly), the 0x0F
  two-byte opcode map (MOVZX r/m8, SETE/SETNE/SETL/SETLE r/m8), SF flag
  modeling, PUSH imm8/imm32, MOVSXD, IMUL imm8/imm32, XCHG, TEST, byte MOV
  (0x88/0x8A with x86 upper-bit-preserving register semantics), CWDE/CDQ.
- **`ps5emu --list-hle`**: dumps the registered HLE module/symbol tables.

### Changed

- Roadmap M2/M3/M4 re-grounded against the research, with partial-ship
  markers; test suite grown 45 → 65 cases (SCE modules, DualSense, command
  processor, interpreter memory addressing).
- Test harness: `REQUIRE_*` macros now increment the failure counter, so an
  aborted case can no longer masquerade as a pass.

### Fixed

- `VirtualMemory.QueryReconstructsContiguousMapping` requested a mapping
  larger than its backing store (latent failure, previously masked by the
  harness bug above); the store now spans offset + mapped size.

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

[Unreleased]: https://github.com/xrchris7/ps5-emulator/compare/v0.2.0...HEAD
[0.2.0]: https://github.com/xrchris7/ps5-emulator/releases/tag/v0.2.0
[0.1.0]: https://github.com/xrchris7/ps5-emulator/releases/tag/v0.1.0