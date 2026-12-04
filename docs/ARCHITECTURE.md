# Architecture

This document describes how `ps5-emulator` is structured, what each subsystem
does today, and how the planned subsystems are designed to fit. It is kept
honest: every claim about "works today" is enforced by the test suite and CI.

> Companion documents: [ROADMAP.md](ROADMAP.md) (what comes next),
> [BUILDING.md](BUILDING.md) (how to compile), and the inline documentation in
> each header under `src/`.

---

## 1. Big picture

```mermaid
flowchart TB
    subgraph APP["ps5emu executable (src/app)"]
        MAIN["main.cpp<br/>self-test + headless demo driver"]
    end

    subgraph CORE["ps5emu_core (src/core)"]
        AS["AddressSpace<br/>commit / release / read / write"]
        VMM["VirtualMemoryManager<br/>page-granular mapping table"]
        PMEM["PhysicalMemory<br/>host backing stores"]
        CPU["CPU scaffolding<br/>Zen 2 x86-64 register model + micro-decoder"]
        HLE["HLE registry<br/>library lifecycle + lookup"]
        PLAT["Audio / Input interfaces<br/>(Null implementations)"]
        LOG["Logging"]
    end

    subgraph GPU["ps5emu_gpu (src/gpu)"]
        IFACE["IGpuDevice abstraction"]
        VK["Vulkan backend (headless)<br/>full pipeline + readback verification"]
        NULLB["Null backend (placeholder)"]
        SPV["Embedded SPIR-V shaders<br/>(generated)"]
    end

    MAIN --> AS
    MAIN --> IFACE
    AS --> VMM --> PMEM
    IFACE --> VK
    IFACE --> NULLB
    VK --> SPV
```

Three static libraries and one executable:

| Target | Type | Depends on | Role |
|---|---|---|---|
| `ps5emu_core` | static lib | — | memory subsystem, logging, CPU/HLE/audio/input interfaces |
| `ps5emu_gpu` | static lib | `ps5emu_core`, (Vulkan) | backend-agnostic GPU device + Vulkan/Null backends |
| `ps5emu_tests` | executable | core + gpu | unit test suite (ctest) |
| `ps5emu` | executable | core + gpu | demo/self-test driver |

## 2. Memory subsystem (works today, fully tested)

The memory subsystem is the foundation everything else builds on, so it is the
first part implemented to production standards.

```mermaid
flowchart LR
    GVA["Guest virtual address<br/>(u64)"] --> TR["translate()"]
    TR --> PT[("page table<br/>std::map&lt;VAddr, PageEntry&gt;")]
    PT --> ENTRY["PageEntry:<br/>store* + offset + protection"]
    ENTRY --> STORE["PhysicalMemory<br/>host vector<u8> backing store"]
```

Three layers, each with a clear responsibility:

1. **`PhysicalMemory`** — a named, contiguous host backing store
   (`std::vector<u8>`). Typed `read<T>/write<T>` accessors are bounds-checked
   and log + throw `std::out_of_range` on violations. Zero-filled at creation.

2. **`VirtualMemoryManager`** — a page-granular mapping table
   (`VAddr -> {store, offset, protection}`, one `std::map` entry per page):
   - `map()` enforces page alignment of base and store offset, page-multiple
     sizes, non-overlap, and fit-within-store.
   - `translate()` is O(log n) and returns `{store*, in-store offset,
     protection}`.
   - `protect()` / `unmap()` operate on ranges and refuse partial coverage.
   - `query()` / `for_each_mapping()` reconstruct contiguous mappings for
     debugging and dumps.
   - Page size is configurable at construction (defaults to 4 KiB) — the
     interface survives swapping the map for a radix/jag table later
     (ROADMAP M2).

3. **`AddressSpace`** — the API future emulated components will use:
   `commit()` allocates a zero-filled store and maps it at a guest address;
   templated `read<T>/write<T>` translate once, then `memcpy`, enforcing page
   protections; `release()` unmaps and drops the store; `dump()` prints a
   region table.

**Protection model.** `Protection` is a bitflag enum (`Read|Write|Execute`)
with `can_read/can_write/can_execute` predicates; every access path checks it.

**What is deliberately not here yet:** MMIO regions, guard pages with fault
handling, copy-on-write, and hugepage-backed stores. The interfaces leave
room for all of them.

## 3. CPU subsystem (interpreter subset — works, tested)

The PS5's CPU complex is **8x AMD Zen 2 cores (x86-64)**. The subsystem ships
in three layers (`src/core/`, namespaces `ps5emu::core::cpu` and
`ps5emu::core::loader`):

### 3.1 Interfaces and scaffolding (`cpu/cpu.h`)

- `CpuConfig` — entry point + core count (hardware reference constant: 8).
- `CoreState` — GPR file (RAX..R15, x86-64 order: RSP = index 4), RIP,
  reduced flags, retired-instruction counter, halt flag.
- `ICpu` — the contract every implementation fulfills: `initialize`,
  `step(state, max_instructions)`, `request_halt`.
- `X86Decoder` — micro-decoder (NOP/HLT/RET) proving the fetch/decode
  plumbing; the full opcode map is ROADMAP M2.

### 3.2 `SimpleCpu` — the working interpreter (v0.2.0)

A real (subset) x86-64 interpreter behind `ICpu`:

- **ISA subset** (documented in `simple_cpu.h`): NOP, HLT, PUSH/POP r64
  (REX.B → r8..r15), MOV r64←imm64 / r32←imm32 / r64←imm32(signed),
  MOV reg↔reg, ADD/SUB/XOR (ModRM register form, set ZF), CMP r64←imm8,
  INC, JMP rel8/rel32, CALL rel32 (pushes return address), RET, JZ/JNZ rel8.
- **REX prefixes** (W/R/B bits) honored on the encodings that use them.
- **Guest memory discipline**: every fetch and every operand access goes
  through `AddressSpace` — so page protections and unmapped-memory faults are
  enforced exactly like an MMU. Faults are recorded in `FaultInfo` (address,
  opcode, reason) and halt the core cleanly; the host process never crashes.
- **Flags**: ZF only so far (bit 6 of `rflags`); CF/OF/SF arrive with the full
  decode-table milestone.
- Deliberately unsupported so far: memory operands (ModRM mod≠3), the
  two-byte opcode map, INT3 traps — each fails loudly with a logged reason.

**Demo:** `ps5emu --run-demo` executes two hand-assembled programs (an
arithmetic loop computing 1+…+10, and a CALL/RET routine using the guest
stack) and dumps the resulting register file.

### 3.3 ELF64 loader (`loader/elf_loader.h`, v0.2.0)

`ElfLoader` validates ELF headers (magic, ELFCLASS64, little-endian,
ET_EXEC, EM_X86_64), loads PT_LOAD segments into an `AddressSpace` with
protections derived from ELF `p_flags`, zero-fills BSS tails, and exposes the
entry point — so `ps5emu --elf prog --run` loads a real x86-64 executable and
executes it on `SimpleCpu`. Relocatable/PIE images are rejected with clear
errors (relocations are roadmap M5). Implemented clean-room from the public
ELF specification.

**No console game or OS image boots yet** — and that is the honest state of
every PS5 emulator effort on earth.

## 4. GPU subsystem (abstraction + working headless Vulkan backend)

```mermaid
flowchart TB
    APP["ps5emu / future core"] --> IFACE["IGpuDevice<br/>initialize / render_frame / shutdown"]
    IFACE --> VK["vulkan::VulkanDevice"]
    IFACE --> NULLB["NullDevice"]
    subgraph VKINT["VulkanDevice internals (headless)"]
        INST["Instance (+optional validation layers)"]
        PHYS["Physical device pick<br/>(discrete > integrated)"]
        IMG["Offscreen RGBA8 color image"]
        RP["Render pass (clear + triangle)"]
        PIPE["Graphics pipeline<br/>embedded SPIR-V, gl_VertexIndex geometry"]
        XFER["Copy to host-visible staging buffer"]
        VERIFY["Pixel readback + verification"]
        INST --> PHYS --> IMG --> RP --> PIPE --> XFER --> VERIFY
    end
```

- **`IGpuDevice`** decouples the emulator from any specific graphics API.
  Backends: `vulkan` (real) and `null` (placeholder for driverless machines).
  The factory degrades gracefully: Vulkan requested but unavailable → warning
  → Null backend.
- **`vulkan::VulkanDevice`** is a complete, windowless Vulkan 1.1 application:
  instance → device selection → logical device with a graphics+transfer queue →
  offscreen color image → render pass → triangle pipeline (shaders embedded as
  SPIR-V, generated by `tools/gen_shaders.sh` from `src/gpu/shaders/*.glsl`) →
  one-shot command buffer → submit + wait → `vkCmdCopyImageToBuffer` →
  host-visible staging memory → **pixel verification**: the demo triangle
  covers the upper-left half of the frame, so the verifier samples one pixel
  inside the triangle (expected `kTriangleColor`) and one near the far corner
  (expected `kClearColor`), with ±2/255 tolerance for unorm rounding.
- Verification runs on real GPUs and on software drivers (Mesa **lavapipe**),
  which is exactly how CI exercises it on headless Linux runners.

**Planned (ROADMAP M3):** windowed swapchain presentation, RDNA2-style command
stream ingestion, descriptor management, and shader translation research. The
object model above (queues, command buffers, pipelines) is what will consume
emulated draw commands.

## 5. HLE framework (registry works, libraries are roadmap)

Console OSes expose kernel libraries to games; emulators re-implement them in
native code ("High Level Emulation"). `src/core/include/ps5emu/core/hle/hle.h`
provides:

- `IHleLibrary` — name/version/`initialize()`/`shutdown()` lifecycle.
- `HleRegistry` — ownership-taking registration (duplicate names rejected),
  ordered initialization, reverse-order shutdown, lookup by name.
- `NullHleLibrary` — a trivial implementation used by tests and as the
  template for real libraries.

Concrete libraries (kernel, renderer, audio, pad, save data, ...) are ROADMAP
M4 work and must be **clean-room implementations from public documentation**.

## 6. Audio & input (interfaces only)

- `IAudioBackend` — config + `render(out_interleaved, frames)` contract;
  `NullAudioBackend` emits silence.
- `IInputProvider` — `poll(PadState&)` contract; `NullInputProvider` reports
  no pad. Real backends (windowing toolkit input, pad HLE) land with M1/M4.

## 7. Logging

`ps5emu/core/log.h` — a tiny streaming logger (`LOG_INFO << "..."`) with
levels, timestamps, source locations, ANSI colors, and a mutex-guarded sink on
stderr. Every module uses it; tests mute it (`LogLevel::Off`) to keep harness
output readable.

## 8. Threading model (planned)

The future runtime will mirror the console's asymmetry:

- **Emu thread(s)** — one per emulated CPU core, stepping guest code.
- **GPU thread** — consumes a command queue, drives `IGpuDevice`.
- **Audio thread** — pulls from a ring buffer rendered by `IAudioBackend`.
- **Presentation thread** — swapchain present + input polling.

Nothing in v0.1.0 is threaded; the interfaces (command submission, frame
results as out-parameters) are designed to be handed across threads without
restructuring.

## 9. Design principles

1. **Clean-room only.** Original code, public documentation, and community
   research. No proprietary code, firmware, BIOS, or copyrighted assets — ever.
2. **Honesty in documentation.** Status tables and roadmap items distinguish
   "works", "interface only", and "not started". Tests + CI enforce the
   "works" claims.
3. **Interfaces before implementations.** Subsystem contracts (`IGpuDevice`,
   `ICpu`, `IHleLibrary`, `IAudioBackend`, `IInputProvider`) are stable first;
   backends/implementations evolve behind them.
4. **No exceptions in hot paths.** Core emulation paths return status codes;
   exceptions are confined to setup/debug helpers (e.g. `PhysicalMemory`
   bounds checks).
5. **Test-first growth.** Every subsystem ships with unit tests in the same
   change; the demo binary doubles as an integration smoke test.
6. **Portable by default.** C++20, CMake ≥ 3.16, no exotic dependencies;
   optional dependencies (Vulkan) degrade gracefully.

## 10. Repository layout

```
ps5-emulator/
├── CMakeLists.txt            # top-level build (options, deps, summary)
├── CMakePresets.json         # debug/release presets
├── .clang-format             # CI-enforced style
├── src/
│   ├── core/                 # ps5emu_core: types, logging, memory, CPU/HLE/audio/input
│   │   ├── include/ps5emu/core/...
│   │   └── src/...
│   ├── gpu/                  # ps5emu_gpu: IGpuDevice + vulkan/ + null backends
│   │   ├── include/ps5emu/gpu/...
│   │   ├── shaders/          # GLSL sources (triangle.vert/.frag)
│   │   └── src/...
│   └── app/                  # ps5emu executable
├── tests/                    # unit tests + minimal harness (ctest)
├── tools/
│   ├── gen_shaders.sh        # GLSL -> SPIR-V -> embedded header
│   └── spv_to_header.py
├── docs/                     # this file, ROADMAP, BUILDING
└── .github/                  # CI, issue/PR templates
```