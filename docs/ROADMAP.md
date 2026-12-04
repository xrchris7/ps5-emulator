# Roadmap

This roadmap is written to be **honest and verifiable**. Each milestone lists
concrete acceptance criteria that CI or a human can check. Timelines are
deliberately absent: emulator milestones are measured in merged work, not
dates, and a solo project moves as fast as its contributors allow.

## Reality check

A complete, retail-game-compatible PS5 emulator is a multi-year, multi-
contributor endeavor. For scale: the PS3 emulator RPCS3 has been under
development since 2011 and is still not fully compatible. This project's first
hard target is therefore modest and achievable:

> **v1.0 = boot and run a simple, freely-licensed homebrew ELF on an
> emulated Zen 2 core with a working Vulkan presentation layer.**

Retail compatibility is a long-tail research goal, pursued in the open.

This roadmap is grounded in a survey of how shipping console emulators are
actually built — RPCS3 (PS3), shadPS4 (PS4), and the 2026 PS5 projects
(KytyPS5, SharpEmu, Prosperity, AnyPS5, RPCSX, shadps5). The findings —
notably that PS5's Zen 2 CPU needs no instruction translation on x86-64
hosts, and that AGC GPU command buffers are standard PM4 packets — live in
**docs/RESEARCH.md** and shaped the v0.3.0 additions below.

---

## M0 — Foundation ✅ (v0.1.0, shipped)

- [x] CMake build system (Linux/macOS/Windows), C++20, warning-clean
- [x] Memory subsystem: physical stores, page-granular virtual memory manager,
      address space with protections — fully unit tested
- [x] Logging framework used by every module
- [x] GPU abstraction (`IGpuDevice`) + Null backend
- [x] Headless Vulkan backend: full pipeline, render, readback, pixel
      verification (works on real GPUs and Mesa lavapipe)
- [x] HLE registry, CPU/CPU-decoder scaffolding, audio/input interfaces
- [x] Test harness + 25 unit tests wired into ctest
- [x] CI: format check + Linux (build/test/Vulkan render) + Windows (MSVC) +
      macOS (Clang)
- [x] Documentation: README, architecture, roadmap, building guide,
      contributing, CoC, GPL-3.0

**Acceptance:** `cmake --build build && ctest --test-dir build &&
./build/bin/ps5emu --backend vulkan --verify` → all green. ✔ Done.

## M1 — Presentation & interaction (target v0.2.0)

Make the emulator *visible and playable-at*:

- [ ] Windowed swapchain presentation (SDL2 or a thin platform layer),
      vsync-paced frame loop
- [ ] Keyboard → pad mapping via the input interface
- [ ] Basic audio backend (WASAPI/CoreAudio/ALSA or miniaudio) with the
      silence-producing Null backend as fallback
- [ ] Frame timing overlay (dev option)

**Acceptance:** a window shows the verified demo scene at display refresh;
keys produce `PadState` changes observable in logs; audio device opens and
mixes silence or a test tone.

## M2 — CPU: decode, interpret, then JIT (target v0.3.0+)

- [ ] Complete x86-64 decode tables for the baseline ISA (prefixes, ModRM,
      SIB, displacements, immediate sizes)
- [x] Reference interpreter behind `ICpu::step` — **shipped in v0.2.0** as
      `SimpleCpu`: documented 20-opcode subset, register-only addressing, REX
      prefixes, ZF flag, guest-memory fetch/access through `AddressSpace` with
      protection enforcement, clean fault model. Tested against
      hand-assembled routines (45-case suite).
- [x] Guest memory integration — **shipped in v0.2.0**: every fetch/read/write
      flows through `AddressSpace`; unmapped/protected access faults and halts
      the core instead of crashing the host.
- [x] Extend the interpreter — **partially shipped in v0.3.0**: ModRM memory
      operands (mod≠3: disp8/disp32, RIP-relative), the 0x0F two-byte opcode
      map (MOVZX, SETE/SETNE/SETL/SETLE), SF flag modeling, PUSH imm,
      MOVSXD, IMUL, XCHG, TEST, byte MOV, CWDE/CDQ. Remaining: SIB addressing,
      CF/OF flags, INT3 debug traps, string/locked/SIMD ops.
- [ ] Thread model skeleton: per-core `CoreState`, deterministic stepping
- [ ] Research spike: JIT structure (x86-64 host on x86-64 guests can use
      simple reinterpretation; other hosts need real translation)

**Acceptance:** ~~interpreter executes a hand-written "hello" routine through
`AddressSpace`-backed guest memory~~ ✔ done (v0.2.0: `ps5emu --run-demo`,
`ps5emu --elf prog --run`); unit tests cover the decoder subset ✔; remaining:
full decode tables validated against a public opcode reference.

## M3 — GPU: from demo pipeline to command streams (target v0.4.0+)

- [x] PM4-style command processor — **shipped in v0.3.0**
      (`gpu::CommandProcessor`): research shows PS5 AGC command buffers are
      standard PM4 type-3 packets (docs/RESEARCH.md §5); this implements the
      subset structure — draw / register / event / DMA / marker packets
      dispatched to an `ICommandSink` — as the ingestion seam.
- [x] End-to-end ingestion demo — **shipped in v0.4.0**
      (`ps5emu --run-agc-demo`): a synthetic AGC-style stream is parsed,
      dispatched, decoded, and verified; packet types carry AGC family
      names (SET_CONTEXT_REG / SET_SH_REG / RELEASE_MEM-style / data-move).
- [ ] Extend toward the full AGC/GNM packet set and feed `IGpuDevice` /
      the Vulkan backend from parsed streams
- [ ] Descriptor set management (buffer/texture descriptors from emulated
      memory)
- [ ] Render target management (multiple RTs, depth/stencil)
- [ ] Shader translation research spike (SPIR-V cross-compilation toolchain)
- [ ] Swapchain/presentation integration from M1

**Acceptance:** a synthetic "command stream" fixture drives the Vulkan backend
to render a verified multi-draw scene without touching backend code from the
caller.

## M4 — HLE libraries & system services (target v0.5.0+)

- [x] HLE module framework — **shipped in v0.3.0** (`hle::SceModule` +
      `register_default_sce_modules`): the shadPS4-style symbols-resolver
      seam with 8 representative system modules (kernel, libc, GNM driver,
      pad, audio out, RTC, display, sysmem) and diagnostic stubs; dump with
      `ps5emu --list-hle`.
- [x] NID-style symbol hashing + hash-based lookup — **shipped in v0.4.0**
      (`hle::nid_of_symbol`, `SceModule::find_by_nid`; documented as our own
      FNV-1a stand-in, NOT firmware NIDs).
- [ ] Real implementations replacing stubs, syscall dispatch, module
      loading from decrypted dumps
- [ ] Save-data interface
- [x] DualSense controller model — **shipped in v0.3.0**
      (`input::DualSenseState`: battery, IMU, touchpad, light bar, adaptive
      triggers, mic mute); libScePad HLE wiring and device backends remain
- [ ] Audio HLE library wiring (`IAudioBackend` consumers)
- [ ] Time/rtc, random, and misc service stubs with deterministic behavior

**Acceptance:** a test "guest program" (native fixture) performs emulated
syscalls through the registry and observes correct side effects in tests.

## M5 — Boot chain & homebrew (target v1.0)

- [x] ELF loading into `AddressSpace` — **shipped in v0.2.0**: `ElfLoader`
      validates ET_EXEC x86-64 images and maps PT_LOAD segments (BSS-tail
      zeroing, flag-derived protections). Relocations (ET_REL/ET_DYN) remain.
- [x] Title metadata + guest filesystem seam — **shipped in v0.5.0**:
      `loader::Sfo` parses `param.sfo` (psdevwiki layout, bounds-checked;
      `ps5emu --sfo-info`) and `loader::VfsRegistry` maps guest paths to host
      directories (longest-prefix mounts, `..`-traversal rejected).
- [ ] Boot flow: reset vector → entry point → `ICpu::step` loop with GPU +
      audio + input services running
- [ ] First freely-licensed homebrew binary boots, renders, and exits
      cleanly

**Acceptance:** `ps5emu --boot hello.elf` runs a homebrew program that draws a
verified frame and halts; CI builds the whole chain. (Loading + interpretation
already work as of v0.2.0 — `ps5emu --elf hello.elf --run`.)

## Beyond v1.0 (long-horizon research)

- Retail disc/ISO loading research (firmware-free where possible)
- Full Zen 2 feature coverage (SIMD, virtualization extensions off-limits)
- Performance work: JIT optimization, GPU pipeline caching, multithreaded
 emu core
- [x] Compatibility reporting infrastructure — **shipped in v0.4.0**:
      CI-validated structured database (`docs/compatibility/`), per-title
      status plus cited landscape reports

## How to influence this roadmap

Open an issue with the `enhancement` label, reference the milestone you care
about, and start with `good first issue`-scoped work in `CONTRIBUTING.md`.
Milestones move when acceptance criteria are met — not before.