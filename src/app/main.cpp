// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ps5-emulator — application entry point.
//
// v0.5.0 modes:
//   (default)     headless GPU demo: render + readback pixel verification
//   --selftest    memory subsystem self-test
//   --run-demo    execute hand-assembled guest programs on the x86-64 interpreter
//   --list-hle    dump the registered HLE system modules and symbol tables
//   --run-agc-demo parse + dispatch a synthetic AGC-style PM4 command stream
//   --elf F       load an ELF64 x86-64 executable into guest memory (--run to execute)
//   --sfo-info F  parse and dump a param.sfo (title metadata)
#include "ps5emu/core/cpu/cpu.h"
#include "ps5emu/core/cpu/simple_cpu.h"
#include "ps5emu/core/hle/sce_modules.h"
#include "ps5emu/core/input/buttons.h"
#include "ps5emu/core/loader/elf_loader.h"
#include "ps5emu/core/loader/sfo.h"
#include "ps5emu/core/log.h"
#include "ps5emu/core/memory/address_space.h"
#include "ps5emu/core/types.h"
#include "ps5emu/core/version.h"
#include "ps5emu/gpu/gnm/command_processor.h"
#include "ps5emu/gpu/gpu_device.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using ps5emu::core::u32;
using ps5emu::core::u64;
using ps5emu::core::u8;
using ps5emu::core::VAddr;
namespace gpu = ps5emu::gpu;

namespace {

constexpr VAddr kGuestCodeBase = 0x8000'0000;
constexpr VAddr kGuestStackBase = 0x8100'0000;
constexpr VAddr kGuestStackTop = 0x8100'2000;

void print_banner() {
    std::cout << "==============================================================\n"
              << " ps5-emulator v" << ps5emu::version_string
              << " — open PS5 emulation research platform\n"
              << " unofficial project — not affiliated with Sony Interactive\n"
              << " Entertainment. Contains no proprietary code or firmware.\n"
              << "==============================================================\n";
}

void print_usage(const char *program) {
    std::cout
        << "Usage: " << program << " [mode] [options]\n"
        << "\n"
        << "Modes:\n"
        << "  (default)              headless GPU demo (render + pixel verification)\n"
        << "  --selftest             memory subsystem self-test\n"
        << "  --run-demo             run hand-assembled guest programs on the interpreter\n"
        << "  --list-hle             list registered HLE system modules and symbols\n"
        << "  --run-agc-demo         parse + dispatch a synthetic AGC-style command stream\n"
        << "  --elf <file>           load an ELF64 x86-64 executable into guest memory\n"
        << "  --sfo-info <file>      parse and dump a param.sfo (titles, versions)\n"
        << "\n"
        << "Options:\n"
        << "  --backend <vulkan|null>  GPU backend (default: vulkan, degrades to null)\n"
        << "  --frames <n>             headless frames to render (default: 1)\n"
        << "  --verify / --no-verify   pixel readback verification (default: on)\n"
        << "  --run                    with --elf: execute the loaded program\n"
        << "  --max-instructions <n>   with --elf/--run-demo: execution cap (default 1000000)\n"
        << "  --version                print version and exit\n"
        << "  -h, --help               show this help\n";
}

// Exercises AddressSpace end-to-end: commit, cross-page write/read, protection
// enforcement, translation and release. No GPU required.
// Minimal ICommandSink for the AGC demo: counts and narrates dispatches.
class DemoCommandSink final : public gpu::ICommandSink {
public:
    void on_draw(u32 count) override {
        ++draws;
        std::cout << "    -> DRAW dispatch (count=" << count << ")\n";
    }
    void on_event_write(u32 event) override {
        ++events;
        std::cout << "    -> EVENT write (event=" << event << ")\n";
    }
    void on_data_move(u32 destination, u32 size) override {
        ++data_moves;
        std::cout << "    -> DATA MOVE (dst=0x" << std::hex << destination << std::dec
                  << ", size=" << size << ")\n";
    }
    u32 draws = 0;
    u32 events = 0;
    u32 data_moves = 0;
};

const char *packet_type_name(gpu::PacketType type) {
    switch (type) {
    case gpu::PacketType::Noop:
        return "NOOP";
    case gpu::PacketType::EventWrite:
        return "EVENT_WRITE (RELEASE_MEM family)";
    case gpu::PacketType::IndirectBuffer:
        return "INDIRECT (rejected)";
    case gpu::PacketType::Draw:
        return "DRAW";
    case gpu::PacketType::SetContextRegister:
        return "SET_CONTEXT_REG";
    case gpu::PacketType::SetShaderRegister:
        return "SET_SH_REG";
    case gpu::PacketType::DataMove:
        return "DATA_MOVE (WRITE_DATA/COPY_DATA/DMA_DATA family)";
    case gpu::PacketType::UserMarker:
        return "USER_MARKER";
    }
    return "UNKNOWN";
}

// End-to-end demo of the guest command-ingestion path (roadmap M3): builds
// a synthetic AGC-style PM4 stream, parses it, dispatches it through the
// command processor, and prints the decoded result. Register offsets are
// illustrative, not real AGC values — full fidelity is M3 work.
bool run_agc_demo() {
    std::vector<u8> stream;
    auto emit = [&stream](gpu::PacketType type, u32 payload0, u32 payload1) {
        u8 slot[16];
        const u32 written = gpu::CommandProcessor::encode(slot, type, 3, payload0, payload1);
        stream.insert(stream.end(), slot, slot + written);
    };

    emit(gpu::PacketType::SetContextRegister, 0x2B28, 0x0001);
    emit(gpu::PacketType::SetShaderRegister, 0x0000, 0x0002);
    emit(gpu::PacketType::DataMove, 0x8100'0000, 0x100); // "vertex buffer upload"
    emit(gpu::PacketType::Draw, 3, 0);
    emit(gpu::PacketType::EventWrite, 1, 0); // submission fence

    const auto packets =
        gpu::CommandProcessor::parse(stream.data(), static_cast<u32>(stream.size()));
    std::cout << "\nAGC command-stream demo: " << packets.size() << " packets parsed\n";
    for (const auto &packet : packets) {
        std::cout << "  " << packet_type_name(packet.type) << "  p0=0x" << std::hex
                  << packet.payload0 << " p1=0x" << packet.payload1 << std::dec << "\n";
    }

    DemoCommandSink sink;
    gpu::CommandProcessor processor;
    processor.execute(packets, sink);
    const gpu::CommandProcessor::Stats &stats = processor.stats();
    std::cout << "  stats: packets=" << stats.packets
              << " register_writes=" << stats.register_writes << " draws=" << stats.draws
              << " events=" << stats.events << " data_moves=" << stats.data_moves
              << " errors=" << stats.errors << "\n";

    const bool ok = packets.size() == 5 && sink.draws == 1 && sink.events == 1 &&
                    sink.data_moves == 1 && stats.register_writes == 2 && stats.errors == 0;
    std::cout << "agc command-stream demo: " << (ok ? "PASS" : "FAIL") << "\n";
    return ok;
}

// Dumps the registered HLE system modules and their symbol tables — the
// guest-visible compatibility surface described in docs/RESEARCH.md.
bool run_hle_listing() {
    auto registry = ps5emu::core::hle::make_default_hle_registry();
    if (registry == nullptr || !registry->initialize_all()) {
        std::cerr << "failed to build the default HLE registry\n";
        return false;
    }
    std::cout << "\nRegistered HLE system modules (" << registry->count() << "):\n";
    for (const auto &name : registry->names()) {
        auto *module = dynamic_cast<ps5emu::core::hle::SceModule *>(registry->find(name));
        if (module == nullptr) {
            std::cout << "  " << name << " (no symbol table)\n";
            continue;
        }
        std::cout << "  " << name << " — " << module->functions().size() << " symbols:\n";
        for (const auto &function : module->functions()) {
            std::cout << "      " << function.name << "\n";
        }
    }
    registry->shutdown_all();
    return true;
}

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

// Commits the standard guest code + stack regions. The code region starts
// writable and is hardened to r-x after programs are loaded (real loaders
// follow the same map-RW -> write -> protect-RX flow).
bool commit_guest_regions(ps5emu::core::AddressSpace &space) {
    using namespace ps5emu::core;
    AddressSpace::CommitOptions code;
    code.name = "guest-code";
    code.base = kGuestCodeBase;
    code.size = 16 * PageSize;
    code.protection = ps5emu::core::Protection::ReadWriteExecute;

    AddressSpace::CommitOptions stack;
    stack.name = "guest-stack";
    stack.base = kGuestStackBase;
    stack.size = 4 * PageSize;
    stack.protection = ps5emu::core::Protection::ReadWrite;

    return space.commit(code) && space.commit(stack);
}

void load_program(ps5emu::core::AddressSpace &space, const std::vector<u8> &program, VAddr at) {
    for (ps5emu::core::Size i = 0; i < program.size(); ++i) {
        space.write<u8>(at + i, program[i]);
    }
}

void print_registers(const ps5emu::core::cpu::CoreState &state) {
    static const char *names[16] = {"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
                                    "r8",  "r9",  "r10", "r11", "r12", "r13", "r14", "r15"};
    for (int row = 0; row < 4; ++row) {
        std::cout << "  ";
        for (int col = 0; col < 4; ++col) {
            const int index = row * 4 + col;
            std::cout << std::left << std::setw(4) << names[index] << "=0x" << std::hex
                      << std::right << std::setw(16) << std::setfill('0') << state.gpr[index]
                      << std::setfill(' ') << std::dec << "  ";
        }
        std::cout << "\n";
    }
    std::cout << "  rip=0x" << std::hex << state.rip << std::dec
              << "  retired=" << state.instructions_retired
              << "  halted=" << (state.halted ? "yes" : "no")
              << "  ZF=" << ((state.rflags & (1u << 6)) ? "1" : "0") << "\n";
}

// Program 1: sum 1..10 in a loop (xor/mov/add/inc/cmp/jnz/hlt) -> rax = 55.
const std::vector<u8> kSumProgram = {
    0x48, 0x31, 0xC0,             // xor rax, rax
    0xB9, 0x01, 0x00, 0x00, 0x00, // mov ecx, 1
    0x48, 0x01, 0xC8,             // add rax, rcx      <- loop head
    0xFF, 0xC1,                   // inc rcx
    0x48, 0x83, 0xF9, 0x0B,       // cmp rcx, 11
    0x75, 0xF5,                   // jnz loop head
    0xF4                          // hlt
};

// Program 2: mov rdi,42; call func; hlt; func: mov rax,rdi; ret -> rax = 42.
const std::vector<u8> kCallProgram = {
    0x48, 0xC7, 0xC7, 0x2A, 0x00, 0x00, 0x00, // mov rdi, 42
    0xE8, 0x04, 0x00, 0x00, 0x00,             // call +4
    0xF4,                                     // hlt (return target)
    0x90, 0x90, 0x90,                         // padding
    0x48, 0x89, 0xF8,                         // mov rax, rdi
    0xC3                                      // ret
};

bool run_cpu_demo(u64 max_instructions) {
    using namespace ps5emu::core;

    LOG_INFO << "--- guest program demo ---";
    AddressSpace space;
    if (!commit_guest_regions(space)) {
        LOG_ERROR << "demo: failed to commit guest regions";
        return false;
    }

    ps5emu::core::cpu::SimpleCpu cpu(space);
    ps5emu::core::cpu::CpuConfig config;
    config.entry_point = kGuestCodeBase;
    config.core_count = 1;
    if (!cpu.initialize(config)) {
        return false;
    }

    bool all_ok = true;

    // Load both programs while the code region is still writable, then harden.
    const VAddr sum_base = kGuestCodeBase;
    const VAddr call_base = kGuestCodeBase + 0x1000;
    load_program(space, kSumProgram, sum_base);
    load_program(space, kCallProgram, call_base);
    space.vmm().protect(kGuestCodeBase, 16 * ps5emu::core::PageSize,
                        ps5emu::core::Protection::ReadExecute);

    // --- Program 1: arithmetic loop ---
    {
        const VAddr base = sum_base;
        auto state = ps5emu::core::cpu::CoreState{};
        state.rip = base;
        state.gpr[4] = kGuestStackTop;
        cpu.step(state, max_instructions);

        std::cout << "\nProgram 1 — sum 1..10 (loop: add/inc/cmp/jnz):\n";
        print_registers(state);
        const bool ok =
            state.halted && !cpu.fault().occurred && state.gpr[0] == 55 && state.gpr[1] == 11;
        std::cout << "  expected rax=55 rcx=11 -> " << (ok ? "PASS" : "FAIL") << "\n";
        all_ok = all_ok && ok;
    }

    // --- Program 2: call/ret through the guest stack ---
    {
        const VAddr base = call_base;
        auto state = ps5emu::core::cpu::CoreState{};
        state.rip = base;
        state.gpr[4] = kGuestStackTop;
        cpu.step(state, max_instructions);

        std::cout << "\nProgram 2 — call/ret with guest stack:\n";
        print_registers(state);
        const bool ok = state.halted && !cpu.fault().occurred && state.gpr[0] == 42 &&
                        state.gpr[7] == 42 && state.gpr[4] == kGuestStackTop;
        std::cout << "  expected rax=42 rdi=42 rsp restored -> " << (ok ? "PASS" : "FAIL") << "\n";
        all_ok = all_ok && ok;
    }

    std::cout << "\nguest program demo: " << (all_ok ? "PASS" : "FAIL") << "\n";
    return all_ok;
}

int run_sfo_info(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "error: cannot open '" << path << "'\n";
        return 1;
    }
    std::vector<u8> image((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    ps5emu::core::loader::Sfo sfo;
    std::string error;
    if (!ps5emu::core::loader::Sfo::parse(image.data(), image.size(), sfo, error)) {
        std::cerr << "error: invalid param.sfo: " << error << "\n";
        return 1;
    }

    std::cout << "param.sfo: " << path << "\n";
    std::cout << "  version : v" << ((sfo.version() >> 8) & 0xFF) << "." << (sfo.version() & 0xFF)
              << "\n";
    std::cout << "  entries : " << sfo.entry_count() << "\n";
    auto print = [&sfo](const char *key) {
        if (sfo.find(key) == nullptr) {
            return;
        }
        std::string text;
        if (sfo.get_string(key, text)) {
            std::cout << "  " << key << " : " << text << "\n";
        } else {
            u32 value = 0;
            const bool got = sfo.get_u32(key, value);
            std::cout << "  " << key << " : " << value << (got ? "" : " (unparsable)")
                      << " (u32)\n";
        }
    };
    print("TITLE_ID");
    print("TITLE");
    print("APP_VER");
    print("SYSTEM_VER");
    return 0;
}

bool run_elf(const std::string &path, bool run, u64 max_instructions) {
    using namespace ps5emu::core;

    LOG_INFO << "--- ELF loader ---";
    AddressSpace space;

    loader::ElfLoader loader;
    const loader::LoadResult result = loader.load_file(path, space);
    if (!result.ok) {
        std::cerr << "elf load failed: " << result.error << "\n";
        return false;
    }

    std::cout << "\nLoaded '" << path << "':\n";
    std::cout << "  entry point: 0x" << std::hex << result.entry_point << std::dec << "\n";
    for (const auto &segment : result.segments) {
        std::cout << "  segment: vaddr=0x" << std::hex << segment.vaddr << std::dec
                  << " filesz=" << segment.filesz << " memsz=" << segment.memsz
                  << " flags=" << segment.flags << "\n";
    }

    if (!run) {
        std::cout << "\n(loaded only — pass --run to execute on the interpreter)\n";
        return true;
    }

    // Provide a guest stack for programs that use one.
    AddressSpace::CommitOptions stack;
    stack.name = "elf-stack";
    stack.base = 0x8200'0000;
    stack.size = 2 * PageSize;
    stack.protection = Protection::ReadWrite;
    if (!space.commit(stack)) {
        std::cerr << "note: could not commit default stack at 0x82000000 (address space "
                     "conflict); running without it\n";
        stack.base = 0; // mark as no-stack
    }

    cpu::SimpleCpu cpu(space);
    cpu::CpuConfig config;
    config.entry_point = result.entry_point;
    if (!cpu.initialize(config)) {
        return false;
    }

    auto state = cpu::CoreState{};
    state.rip = result.entry_point;
    state.gpr[4] = stack.base != 0 ? stack.base + PageSize : 0;

    cpu.step(state, max_instructions);

    std::cout << "\nExecution result:\n";
    print_registers(state);
    if (cpu.fault().occurred) {
        std::cout << "  FAULT: " << cpu.fault().reason << " at 0x" << std::hex
                  << cpu.fault().address << std::dec << "\n";
    }
    return state.halted;
}

} // namespace

int main(int argc, char **argv) {
    std::string backend = "vulkan";
    std::string elf_path;
    u32 frames = 1;
    u64 max_instructions = 1'000'000;
    bool verify = true;
    bool selftest = false;
    bool list_hle = false;
    bool agc_demo = false;
    bool cpu_demo = false;
    bool run_elf_mode = false;
    std::string sfo_path;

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
        } else if (arg == "--list-hle") {
            list_hle = true;
        } else if (arg == "--run-agc-demo") {
            agc_demo = true;
        } else if (arg == "--run-demo") {
            cpu_demo = true;
        } else if (arg == "--run") {
            run_elf_mode = true;
        } else if (arg == "--elf" && i + 1 < argc) {
            elf_path = argv[++i];
        } else if (arg == "--sfo-info" && i + 1 < argc) {
            sfo_path = argv[++i];
        } else if (arg == "--backend" && i + 1 < argc) {
            backend = argv[++i];
        } else if (arg == "--frames" && i + 1 < argc) {
            frames = static_cast<u32>(std::strtoul(argv[++i], nullptr, 10));
        } else if (arg == "--max-instructions" && i + 1 < argc) {
            max_instructions = std::strtoull(argv[++i], nullptr, 10);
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

    if (!elf_path.empty() && !run_elf_mode) {
        run_elf_mode = false; // load-only unless --run is given
    }

    print_banner();
    std::cout.flush(); // keep banner ahead of stderr logs when redirected

    if (list_hle) {
        const bool ok = run_hle_listing();
        return ok ? 0 : 1;
    }

    if (agc_demo) {
        const bool ok = run_agc_demo();
        return ok ? 0 : 1;
    }

    if (!sfo_path.empty()) {
        return run_sfo_info(sfo_path);
    }

    if (selftest) {
        const bool ok = run_memory_selftest();
        std::cout << "\nself-test: " << (ok ? "PASS" : "FAIL") << "\n";
        return ok ? 0 : 1;
    }

    if (cpu_demo) {
        const bool ok = run_cpu_demo(max_instructions);
        return ok ? 0 : 1;
    }

    if (!elf_path.empty()) {
        const bool ok = run_elf(elf_path, run_elf_mode, max_instructions);
        return ok ? 0 : 1;
    }

    if (frames == 0) {
        frames = 1;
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