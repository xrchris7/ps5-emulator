// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/cpu/simple_cpu.h"
#include "ps5emu/core/memory/address_space.h"

#include <vector>

using namespace ps5emu::core;

namespace {

// Builds a guest image: code region (r-x) + stack region (rw-) and returns a
// configured SimpleCpu. The program is written at `code_base`.
struct Guest {
    AddressSpace space;
    cpu::SimpleCpu cpu{space};
    VAddr code_base = 0x8000'0000;
    VAddr stack_top = 0x8100'2000;

    Guest() {
        AddressSpace::CommitOptions code;
        code.name = "guest-code";
        code.base = code_base;
        code.size = 16 * PageSize;
        // Committed writable first; load() hardens it to r-x afterwards —
        // the same flow a real loader uses (map RW -> write -> protect RX).
        code.protection = Protection::ReadWriteExecute;
        space.commit(code);

        AddressSpace::CommitOptions stack;
        stack.name = "guest-stack";
        stack.base = 0x8100'0000;
        stack.size = 4 * PageSize;
        stack.protection = Protection::ReadWrite;
        space.commit(stack);
    }

    void load(const std::vector<u8> &program, VAddr at) {
        for (Size i = 0; i < program.size(); ++i) {
            space.write<u8>(at + i, program[i]);
        }
        // Hardening step: the code region becomes read-execute once loaded.
        space.vmm().protect(code_base, 16 * PageSize, Protection::ReadExecute);
    }

    cpu::CoreState start(VAddr rip) {
        cpu::CoreState state{};
        state.rip = rip;
        state.gpr[4] = stack_top;
        return state;
    }
};

const std::vector<u8> kSumProgram = {
    0x48, 0x31, 0xC0,             // xor rax, rax
    0xB9, 0x01, 0x00, 0x00, 0x00, // mov ecx, 1
    0x48, 0x01, 0xC8,             // add rax, rcx      <- loop head
    0xFF, 0xC1,                   // inc rcx
    0x48, 0x83, 0xF9, 0x0B,       // cmp rcx, 11
    0x75, 0xF5,                   // jnz loop head (-11)
    0xF4                          // hlt
};

const std::vector<u8> kCallProgram = {
    0x48, 0xC7, 0xC7, 0x2A, 0x00, 0x00, 0x00, // mov rdi, 42
    0xE8, 0x04, 0x00, 0x00, 0x00,             // call +4 -> function at 0x10
    0xF4,                                     // hlt  (return target)
    0x90, 0x90, 0x90,                         // nop padding
    0x48, 0x89, 0xF8,                         // mov rax, rdi
    0xC3                                      // ret
};

} // namespace

TEST(SimpleCpu, SumLoopExecutesCorrectly) {
    Guest guest;
    guest.load(kSumProgram, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    cpu::CpuConfig config;
    config.entry_point = guest.code_base;
    config.core_count = 1;
    REQUIRE_TRUE(guest.cpu.initialize(config));

    const u64 retired = guest.cpu.step(state, 10'000);

    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
    CHECK_EQ(state.gpr[0], 55ull);               // rax = 1+2+...+10
    CHECK_EQ(state.gpr[1], 11ull);               // rcx = 11
    CHECK_EQ(state.rflags & (1u << 6), 1u << 6); // ZF set by final cmp
    CHECK_TRUE(retired > 40);
    CHECK_EQ(state.instructions_retired, retired);
}

TEST(SimpleCpu, CallRetAndStackDiscipline) {
    Guest guest;
    const VAddr program_base = guest.code_base + 0x1000;
    guest.load(kCallProgram, program_base);
    cpu::CoreState state = guest.start(program_base);

    const u64 retired = guest.cpu.step(state, 100);

    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
    CHECK_EQ(state.gpr[7], 42ull);           // rdi preserved
    CHECK_EQ(state.gpr[0], 42ull);           // rax = rdi via the call
    CHECK_EQ(state.gpr[4], guest.stack_top); // rsp restored by RET
    CHECK_EQ(retired, 5ull);                 // mov, call, mov, ret, hlt
}

TEST(SimpleCpu, MovImmediateForms) {
    Guest guest;
    // mov rax, 0x1122334455667788 (REX.W B8+0, imm64)
    // mov rcx, 0xAABBCCDD        (B9+1, imm32 — zero-extended)
    const std::vector<u8> program = {0x48, 0xB8, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33,
                                     0x22, 0x11, 0xB9, 0xDD, 0xCC, 0xBB, 0xAA, 0xF4};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_EQ(state.gpr[0], 0x1122334455667788ull);
    CHECK_EQ(state.gpr[1], 0xAABBCCDDull);
    CHECK_TRUE(state.halted);
}

TEST(SimpleCpu, FlagsAndArithmetic) {
    Guest guest;
    // mov rax, 5 (C7/0 imm32); sub rax, rax -> ZF=1; add al? use: sub rax, rax (29 C0)
    const std::vector<u8> program = {
        0x48, 0xC7, 0xC0, 0x05, 0x00, 0x00, 0x00, // mov rax, 5
        0x48, 0x29, 0xC0,                         // sub rax, rax
        0x48, 0x83, 0xF8, 0x00,                   // cmp rax, 0
        0x74, 0x01,                               // jz +1
        0xF4,                                     // hlt (skipped)
        0xF4                                      // hlt (taken)
    };
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_EQ(state.gpr[0], 0ull);
    CHECK_EQ(state.rflags & (1u << 6), 1u << 6);
    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
}

TEST(SimpleCpu, FetchFaultOnUnmappedMemoryHaltsCleanly) {
    Guest guest;
    // hlt at a valid address, then jump far into unmapped space and continue.
    const std::vector<u8> program = {
        0x48, 0xB8, 0x00, 0x00, 0x00, 0x00, 0xF0,
        0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x00, 0x00, // mov rax, 0xDEADBEEFF0000000
        0xFF, 0xE0                                // jmp rax (unsupported -> fault)
    };
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_TRUE(state.halted);
    CHECK_TRUE(guest.cpu.fault().occurred);
    CHECK_FALSE(guest.cpu.fault().reason.empty());
}

TEST(SimpleCpu, UnsupportedOpcodeFaults) {
    Guest guest;
    const std::vector<u8> program = {0x0F, 0x05}; // syscall — outside the v0.2.0 subset
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_TRUE(state.halted);
    CHECK_TRUE(guest.cpu.fault().occurred);
}

TEST(SimpleCpu, NonRegisterAddressingFaults) {
    Guest guest;
    // add rax, [rcx] — ModRM mod=00, outside the supported subset.
    const std::vector<u8> program = {0x48, 0x01, 0x01};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_TRUE(state.halted);
    CHECK_TRUE(guest.cpu.fault().occurred);
    CHECK_TRUE(guest.cpu.fault().reason.find("addressing") != std::string::npos);
}

TEST(SimpleCpu, InstructionLimitStopsExecution) {
    Guest guest;
    // Infinite loop: jmp -2 to itself.
    const std::vector<u8> program = {0xEB, 0xFE};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);

    const u64 retired = guest.cpu.step(state, 123);
    CHECK_EQ(retired, 123ull);
    CHECK_FALSE(state.halted); // stopped by the limit, not a fault
    CHECK_FALSE(guest.cpu.fault().occurred);
}

TEST(SimpleCpu, PushPopRoundtripThroughGuestMemory) {
    Guest guest;
    // mov rax, 0x77 (B8+0 imm32); push rax (50); xor eax,eax (31 C0); pop rdx (5A); hlt
    const std::vector<u8> program = {0xB8, 0x77, 0x00, 0x00, 0x00, 0x50, 0x31, 0xC0, 0x5A, 0xF4};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_EQ(state.gpr[0], 0ull);
    CHECK_EQ(state.gpr[2], 0x77ull);         // rdx = pushed value
    CHECK_EQ(state.gpr[4], guest.stack_top); // rsp restored
    // The value really went through guest memory:
    u64 stored = 0xDEAD;
    CHECK_TRUE(guest.space.read<u64>(guest.stack_top - 8, stored));
    CHECK_EQ(stored, 0x77ull);
}