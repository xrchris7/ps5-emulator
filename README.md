<div align="center">

# 🎮 ps5-emulator

**An open-source PS5 emulation research platform — clean-room, original code only.**

[![CI](https://github.com/xrchris7/ps5-emulator/actions/workflows/ci.yml/badge.svg)](https://github.com/xrchris7/ps5-emulator/actions/workflows/ci.yml)
![License](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)
![C++](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)
![Status](https://img.shields.io/badge/status-v0.2.0-orange.svg)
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

## What works today (v0.5.0)

| Component | Status | Details |
|---|---|---|
| Build system | ✅ working | CMake ≥ 3.16, C++20, Linux/macOS/Windows, warning-clean, optional ASan/UBSan |
| Virtual memory subsystem | ✅ working + tested | page-granular mapping, protections, overlap/alignment enforcement |
| Physical memory + address space | ✅ working + tested | commit/release, bounds-checked typed access, dumps |
| Logging framework | ✅ working | leveled, timestamped, colored, thread-safe |
| HLE library framework | ✅ working + tested | registry + **8 representative SCE system modules** with symbol tables and stub implementations (the shadPS4-style resolver seam) — dump them with `ps5emu --list-hle` |
| **x86-64 interpreter** | ✅ **working + tested** | 35+-opcode subset: register **and memory operands** (disp8/disp32, RIP-relative), 0x0F two-byte map (MOVZX, SETcc), REX prefixes, ZF/SF flags, faults on unmapped/protected guest memory |
| **ELF64 loader** | ✅ **working + tested** | validates ET_EXEC x86-64 images, loads PT_LOAD segments into guest memory, entry point; relocations/PIE = roadmap |
| **`param.sfo` parser + VFS** | ✅ **working + tested** | psdevwiki-layout title metadata (`--sfo-info`) and a mount registry with longest-prefix resolution + traversal protection — first M5 boot-chain pieces |
| GPU abstraction + Null backend | ✅ working | `IGpuDevice`, graceful degradation |
| **Vulkan backend (headless)** | ✅ **working + verified** | full pipeline, render, host readback, **pixel verification** |
| **GPU command processor** | ✅ **working + tested** | PM4-style (AGC/GNM family: SET_CONTEXT_REG, SET_SH_REG, DRAW, event, data-move) parsing + dispatch — the ingestion seam real console GPUs use; try `ps5emu --run-agc-demo` |
| **Compatibility database** | ✅ working + CI-validated | structured per-title status (`docs/compatibility/`): honestly `not-implemented` for retail titles today, plus cited/dated landscape reports (Astro Bot included) |
| Input layer | ✅ partial | button constants + dead-zone math + **DualSense model** (battery, IMU, touchpad, light bar, adaptive triggers — tested); device backends = M1/M4 |
| Audio backend | 📐 interface only | Null implementation; real backend = roadmap M1 |
| CPU: full ISA + JIT | 🚧 roadmap | M2 — the interpreter is the reference the JIT will be validated against |
| Windowed presentation | 🚧 not started | roadmap M1 |
| Boot chain / games | 🚧 started (M5) | `param.sfo` + VFS shipped in v0.5.0; v1.0 target: freely-licensed homebrew |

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

### …and it executes guest programs

v0.2.0 adds a real (subset) x86-64 interpreter and an ELF64 loader. This is
a hand-assembled loop computing 1+2+…+10 **through the protected guest memory
subsystem**, plus CALL/RET discipline via a guest stack:

```console
$ ./build/bin/ps5emu --run-demo
Program 1 — sum 1..10 (loop: add/inc/cmp/jnz):
  rax =0x0000000000000037  rcx =0x000000000000000b  rdx =0x...  ...
  rsp =0x0000000081002000  ...
  rip=0x80000014  retired=43  halted=yes  ZF=1
  expected rax=55 rcx=11 -> PASS

Program 2 — call/ret with guest stack:
  rax =0x000000000000002a  ...  rdi =0x000000000000002a  ...
  expected rax=42 rdi=42 rsp restored -> PASS
```

And it loads + runs a real ELF file end-to-end:

```console
$ ./build/bin/ps5emu --elf hello.elf --run
  entry point: 0x81000000
  segment: vaddr=0x81000000 filesz=6 memsz=6 flags=7
Execution result:
  rax =0x000000000000002a  ...  retired=2  halted=yes
```

## Quick start

```bash
# Linux (Debian/Ubuntu) — Vulkan deps are optional but recommended:
sudo apt install -y cmake g++ libvulkan-dev mesa-vulkan-drivers

cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j"$(nproc)"

ctest --test-dir build --output-on-failure              # 45 unit tests
./build/bin/ps5emu --selftest                           # memory self-test
./build/bin/ps5emu --run-demo                           # guest program demo
./build/bin/ps5emu --elf my.elf --run                   # load + run an ELF64
./build/bin/ps5emu --sfo-info param.sfo                 # dump title metadata
./build/bin/ps5emu --backend vulkan --frames 3 --verify # render demo

# Optional: AddressSanitizer + UndefinedBehaviorSanitizer
cmake -B build-san -DCMAKE_BUILD_TYPE=Debug -DPS5EMU_ENABLE_SANITIZERS=ON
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
| **M2** | CPU: full x86-64 decode + interpreter (+ JIT research) | 🚧 **in progress** — interpreter + ELF loader in v0.2.0; memory operands + two-byte opcode map in v0.3.0 |
| **M3** | GPU: command streams, descriptors, shader translation | 🚧 PM4-style command processor shipped in v0.3.0 |
| **M4** | HLE libraries: kernel services, save data, controller | 🚧 SCE module registry + DualSense model shipped in v0.3.0 |
| **M5 / v1.0** | Boot chain: run a freely-licensed homebrew ELF end-to-end | target — ELF loading already works (v0.2.0) |

Honest milestones with acceptance criteria: **[docs/ROADMAP.md](docs/ROADMAP.md)**.
Architecture grounded in a survey of how real console emulators are built
(RPCS3, shadPS4, and the 2026 PS5 projects): **[docs/RESEARCH.md](docs/RESEARCH.md)**.

## Compatibility database

Versioned and **CI-validated**: `docs/compatibility/compatibility.json`
records per-title support — for this project (honestly `not-implemented`
for every retail title as of v0.4.0: no AGC GPU translation, no shader
recompilation, no complete system HLE) and for the wider PS5 emulation
landscape (cited, dated community reports — Astro Bot included). Validate
locally with `python3 tools/check_compatibility.py`; CI fails on any
schema violation. See `docs/compatibility/README.md` for the schema and
how to contribute results.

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