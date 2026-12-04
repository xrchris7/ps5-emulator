# Industry Research: How Real Console Emulators Are Built

> **Status:** research document grounding the ps5-emulator architecture.
> Compiled 2026-12-04 from public sources (listed at the bottom). Nothing
> here contains proprietary code, firmware, keys, or SDK material — only
> publicly documented architecture and community knowledge, used to inform
> clean-room design decisions in this repository.

## 1. Why this document exists

A "PS5 emulator" is not one technology — it is a stack of very different
problems (CPU execution, GPU command translation, system-library
reimplementation, content decryption, timing accuracy). Before writing more
code, this project surveyed how the emulator industry actually solves each
layer, so the architecture here follows proven patterns instead of
inventing them. Every design decision shipped in v0.3.0 traces to a finding
below.

## 2. The PS5 target, in hardware terms

| Component | PS5 reality | Emulation consequence |
|---|---|---|
| CPU | 8× AMD Zen 2 cores, ~3.5 GHz (x86-64) | **No instruction translation needed on x86-64 hosts** — guest code can run natively. This is why every 2026 PS5 project (shadps5, KytyPS5, SharpEmu, Prosperity) executes game code on the host CPU instead of recompiling it. |
| GPU | RDNA 2, 36 CUs, ~10.28 TFLOPS | Must be fully emulated: Sony's AGC command buffers are decoded from **standard PM4 packets** into Vulkan/Metal calls; RDNA shader binaries are recompiled to SPIR-V. |
| Kernel | FreeBSD-based Orbitalis running **under a hypervisor** | Games assume platform services; the hypervisor layer matters for accuracy work (and is why homebrew kernel access is a research topic), but a PC emulator primarily needs the *service surface* (syscalls), not the hypervisor itself. |
| Memory | 16 GB unified GDDR6 | Guest physical memory model; unified memory simplifies buffer sharing between CPU/GPU emulation. |
| Content | Games/firmware encrypted; decrypted dumps required | Every legitimate project requires users to dump and decrypt content from consoles they own. No project ships keys, firmware, or games. |

**Key structural insight:** because the PS5 CPU is x86-64, the hardest part
of emulating older consoles (foreign ISA recompilation — what RPCS3 does for
PowerPC) largely disappears. The hard parts shift to **GPU command
translation**, **system-library reimplementation (HLE)**, and **timing/
synchronization accuracy**. This matches where every 2026 project reports
its blockers: GPU command streams and system software, not CPU.

## 3. Case study: RPCS3 (PS3) — the recompiler hierarchy

RPCS3 (in development since 2011) emulates the Cell Broadband Engine:
one PowerPC-based PPE plus eight vector SPUs with separate local stores.

- **Three execution tiers per CPU type:** interpreter (accuracy reference),
  LLVM recompiler (PPU: guest instructions → LLVM IR → native code, x86-64
  and ARM64 since Dec 2024), and ASMJIT recompiler (SPU: direct machine-code
  emission for tight SIMD loops without LLVM's optimization pipeline).
- **SPU vectors map cleanly to SSE/AVX** (128-bit guest → 128-bit host) —
  one of the few places a foreign ISA gives you a free translation.
- **A dedicated SPU LLVM recompiler with CFG analysis, SSA construction, and
  store elimination** fixed a class of timing bugs the mechanical ASMJIT
  path couldn't; some games only work at high SPU accuracy.
- **Vulkan is the preferred renderer** because it maps closely to how the
  RSX GPU works at a low level.
- Performance is dominated by single-thread PPE recompiler speed — high-IPC
  desktop CPUs matter more than core count.

**Lesson adopted here:** keep the interpreter as the *reference execution
path* that a future JIT is validated against (exactly our `SimpleCpu`
role), and prefer Vulkan as the host graphics API (already done).

## 4. Case study: shadPS4 (PS4) — the compatibility-layer blueprint

shadPS4 (started 2022 by a PCSX2 founder) is the closest working analogue
to what this project aspires to, and the most instructive:

- **The CPU is not emulated at all.** Guest x86-64 code runs natively on
  x86-64 hosts. The emulator is "part LLE, part HLE, and a GPU emulator."
- **HLE via a symbols resolver:** C++ reimplementations of PS4 system
  libraries are registered at startup (`Libraries::InitHLELibs` in
  `src/core/libraries/libs.cpp`) mapping **symbol names and NID hashes** to
  host functions using the `PS4_SYSV_ABI` calling convention. The linker
  patches the game's import jump tables to point directly at those host
  implementations. If decrypted `.sprx` modules are present, LLE is
  preferred; HLE is the fallback.
- **Library coverage is the compatibility surface:** kernel (threading,
  sync, event flags, filesystem), libc (`libSceLibcInternal` — even
  `strcpy_s`/`strcmp` are HLE'd), GPU driver (`libSceGnmDriver`,
  `libSceVideoOut`), input (`libScePad` with touchpad + motion), audio
  (SDL/OpenAL backends, 3D audio, AJM), network (socket abstraction onto
  host POSIX/WinSock), and PSN/social services.
- **GPU: PM4 packets → Vulkan.** The guest fills command buffers; the
  emulator has **no render loop** — it renders when the guest submits.
  Submitted streams are parsed as **PM4 packets** (reset, register writes,
  draws/dispatches, DMA moves) by the Liverpool command processor, using
  coroutine-based scheduling across graphics/compute/constant engines.
  Draw packets trigger pipeline compilation (GCN → SPIR-V) and a Vulkan
  draw. Command buffers come in DCB/CCB/ACB flavors with a "DingDong"
  doorbell mechanism for async submission signaling.
- **Shader pipeline is a first-class subsystem:** GCN bytecode → IR →
  SPIR-V, with CFG reconstruction, optimization passes, resource patching,
  plus multi-level caching (program cache, specialization constants,
  pipeline serialization, graphics-pipeline key hashing).
- **Guest environment:** VFS mount points map PS4 paths to host
  directories; `param.sfo` metadata drives title ID/SDK/firmware checks;
  per-game TOML config overrides a global config.
- **Content policy:** requires decrypted firmware and user-dumped, decrypted
  game files (EBOOT.BIN + data). Ships nothing proprietary. Reached
  milestones like booting Bloodborne (July 2024) and broad Unity support
  (Dec 2024) — years of per-game HLE work.

**Lessons adopted here (v0.3.0 implements the first three):**

1. A registry-based HLE seam: named modules → symbol tables → host
   implementations (`hle::SceModule`, shipped).
2. Guest-driven rendering via a command-stream processor rather than a
   fixed render loop (`gpu::CommandProcessor`, shipped as the PM4-style
   ingestion seam).
3. Interpreter-as-reference-path for CPU work (shipped in v0.2.0; note the
   end state for retail PS5 code is *native execution*, with the interpreter
   serving homebrew/debug/accuracy roles).
4. Later: VFS mount points + param.sfo-style metadata (M5), shader
   translation pipeline with caching (M3), guest-driven presentation (M1).

## 5. The PS5-specific scene (2026)

Public projects as of late 2026 — none ships games, keys, or firmware; all
require decrypted dumps from consoles the user owns:

| Project | Approach | Status (public reports) |
|---|---|---|
| **KytyPS5** | Traditional emulator, C++, Windows (Linux planned) | Boots UE4/UE5 + Unity titles; frequent test releases |
| **SharpEmu** | Emulator, C#, Vulkan + SPIR-V pipeline | 61 of 97 tested titles reach gameplay; 42 rated playable, mostly smaller games |
| **Prosperity** | Emulator, Linux/Android; requires AVX/SSE4.2/BMI1, Vulkan 1.4 | Dead Cells, Isaac, Minecraft (PS5 versions) in gameplay |
| **AnyPS5** | **Recomp**: relinks the game's ELF against reimplemented PS5 system libraries into a native PE/ELF (Proton-like) | ~89% of known library functions rebuilt; four games playable; bigger titles stop at menus |
| **RPCSX** | RPCS3 branch targeting PS4/PS5 | Boots the PS5 system shell and safe mode; audio + controller working; full games in development |
| **shadps5** | **Static recomp**: translates PS4/PS5 executables to native programs ahead of time; runtime implements console libraries; AGC/GNM PM4 → Vulkan 1.3/Metal 3; texture detiling in GPU compute | Experimental; "do not expect flawless gameplay" |

Cross-cutting findings:

- **AGC command buffers are standard PM4 type-3 packets** — public emulator
  code frames them generically: `SET_CONTEXT_REG`, `SET_SH_REG`,
  `RELEASE_MEM`, `WRITE_DATA`, `COPY_DATA`, `DMA_DATA`,
  `DISPATCH_INDIRECT`, etc. Sony-specific register usage appears in
  draw/CB/DB packets. (The BC-250 native-GPU project confirms this framing
  and even feeds raw AGC streams to amdgpu on gfx1013-class hardware
  without translation.)
- **Intel hosts can need an extra conversion step** because PS5 code can
  use AMD-specific instructions — a real accuracy/correctness concern, not
  a footnote.
- **System libraries are the long pole**: AnyPS5's ~89% coverage is
  "known functions," and the total keeps growing. Compatibility is
  measured in reimplemented library functions, one at a time.
- **No project offers a playable console-equivalent experience yet** —
  demos show boot progress, menus, and short gameplay bursts on high-end
  PCs. Any site claiming a full-speed PS5 emulator with the whole library,
  or offering ROM/BIOS/firmware downloads, is fraudulent.

## 6. Legal landscape (summary)

- Emulators themselves are legal when built clean-room, per *Sony v.
  Connectix* and *Sony v. Bleem* (US).
- The DMCA restricts circumventing access controls; 2024 Library of
  Congress exemptions covered institutional preservation, not consumer
  decryption of PS5 firmware or games.
- Consequently: this project ships **no keys, firmware, BIOS, or games**,
  documents that users must provide their own decrypted dumps, and keeps
  all reverse-engineering knowledge to public community sources (clean-room
  rules in CONTRIBUTING.md).

## 7. Gap analysis: ps5-emulator v0.2.0 vs. the real thing

| Layer | Real emulators have | v0.2.0 had | v0.3.0 adds |
|---|---|---|---|
| CPU | Native execution or multi-tier recompilers | 20-opcode interpreter, register-only addressing | ModRM memory operands, 0x0F two-byte map, SF flag, ~15 more opcodes |
| GPU | Full PM4/AGC parsing + shader translation + caching | Fixed demo pipeline, Vulkan + null backends | PM4-style command processor (draw/reg/event/DMA packets → sink) |
| System libraries | Hundreds of HLE'd modules with NID resolution | Generic HLE registry lifecycle | 8 representative SCE modules with symbol tables + stubs |
| Input | Full controller HLE (pad/move/touch/motion) | Button constants + dead-zone math | DualSense model (battery, IMU, touch, light bar, adaptive triggers) |
| Audio | Backend + 3D audio + job manager | Backend interface + null backend | (unchanged — interface was already correct) |
| Boot chain | param.sfo, VFS mounts, decrypted-content workflow | ELF64 loader | (M5 — documented in ROADMAP) |
| Accuracy tooling | Per-title compat databases, debuggers | Test suite + CI | (long-horizon) |

## 8. What this means for the roadmap

The research *confirms* the roadmap's shape and sharpens it:

1. **M1 (presentation/input)** — guest-driven presentation, not a fixed
   render loop (shadPS4 pattern).
2. **M2 (CPU)** — interpreter stays the reference path; the *retail* path
   for x86-64 hosts is native execution with a translation safety net for
   AMD-only instructions (AnyPS5/shadps5 pattern). JIT recompilation
   becomes a performance project, not a correctness prerequisite.
3. **M3 (GPU)** — extend the v0.3.0 command processor to the full AGC/GNM
   packet set, then shader translation (GCN/RDNA → SPIR-V) with pipeline
   caching (shadPS4's Liverpool + pipeline-cache pattern).
4. **M4 (HLE)** — grow the v0.3.0 module registry symbol-by-symbol toward
   real implementations; NID hashing for resolution; pad/audio/rtc first.
5. **M5 (boot chain)** — VFS mount points, param.sfo-style metadata,
   user-dumped decrypted content workflow, homebrew boot target.

## 9. Sources

- shadPS4 Wiki — "VI. Emulator Design [Devs]":
  <https://github.com/shadps4-emu/shadPS4/wiki/VI.-Emulator-Design-%5BDevs%5D>
- shadPS4 DeepWiki — High-Level Emulation (HLE):
  <https://deepwiki.com/shadps4-emu/shadPS4/6-high-level-emulation-(hle)>
- shadPS4 DeepWiki — Graphics System / core architecture:
  <https://deepwiki.com/shadps4-emu/shadPS4/3-core-architecture>
- Emulation General Wiki — shadPS4:
  <https://emulation.gametechwiki.com/index.php/ShadPS4>
- RPCS3 DeepWiki — JIT Compilation and Recompilation:
  <https://deepwiki.com/RPCS3/rpcs3/2.2.3-jit-compilation-and-recompilation>
- F. Haroun, "How RPCS3 Emulates the PS3" (DEV Community, Mar 2026):
  <https://dev.to/fares_haroun_843cfa2d784e/how-rpcs3-emulates-the-ps3-and-why-it-took-a-decade-of-unreasonable-effort-17kk>
- pcgaming.io — "PS5 emulation in 2026: progress and blockers" (Oct 2026):
  <https://pcgaming.io/en-us/blog/ps5-emulators-progress>
- AllThingsHow — "PS5 Emulation on PC: KytyPS5, AnyPS5, and What Runs Now"
  (Oct 2026): <https://allthings.how/ps5-emulation-on-pc-kytyps5-anyps5-and-what-runs-now/>
- shadps5 (static PS4/PS5 recomp emulator): <https://shadps5.com/>
- RedMadKnight/BC-250 — native PS5 AGC GPU path on gfx1013 (PM4 type-3
  packet framing, register tables): <https://github.com/RedMadKnight/BC5>
- Digital Citizen / Wccftech — "Byepervisor Reborn" hypervisor exploit
  coverage (Oct 2026), for the PS5 hypervisor context:
  <https://www.digitalcitizen.life/ps5-hypervisor-exploit-reaches-firmware-13-60-but-it-is-not-a-full-jailbreak-yet/>