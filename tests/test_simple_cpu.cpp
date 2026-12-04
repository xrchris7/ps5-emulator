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
        // Re-open the code region for writing first: an earlier load() may
        // have hardened it to read-execute, and writes to RX pages fail.
        // Same map-RW -> write -> protect-RX flow a real loader uses.
        space.vmm().protect(code_base, 16 * PageSize, Protection::ReadWriteExecute);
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

TEST(SimpleCpu, MemoryOperandsLoadAndStore) {
    Guest guest;
    // mov rsi, 0x81001000; mov eax, 42; mov [rsi], rax; mov [rsi+8], rax;
    // mov rax, [rsi+0x1010] (disp32); mov rax, [rsi]; hlt
    const std::vector<u8> program = {
        0x48, 0xBE, 0x00, 0x10, 0x00, 0x81, 0x00, 0x00, 0x00, 0x00, // mov rsi, 0x81001000
        0xB8, 0x2A, 0x00, 0x00, 0x00,                               // mov eax, 42
        0x48, 0x89, 0x06,                                           // mov [rsi], rax
        0x48, 0x89, 0x46, 0x08,                                     // mov [rsi+8], rax (disp8)
        0x48, 0x8B, 0x86, 0x10, 0x10, 0x00, 0x00, // mov rax, [rsi+0x1010] (disp32)
        0x48, 0x8B, 0x06,                         // mov rax, [rsi]
        0xF4                                      // hlt
    };
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 20);

    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
    CHECK_EQ(state.gpr[0], 42ull); // final load came back through memory
    u64 stored8 = 0;
    CHECK_TRUE(guest.space.read<u64>(0x8100'1008, stored8));
    CHECK_EQ(stored8, 42ull);
}

TEST(SimpleCpu, RipRelativeMemoryOperand) {
    Guest guest;
    // mov rax, [rip+0x12] loads inline data at offset 0x19; a jmp over the
    // data lands on the trailing hlt so execution never decodes data bytes.
    // Proves RIP-relative addressing flows through protected AddressSpace.
    const std::vector<u8> program = {
        0x48, 0x8B, 0x05, 0x12, 0x00, 0x00, 0x00,       // mov rax, [rip+0x12]  (offsets 0-6)
        0xEB, 0x18,                                     // jmp +0x18 -> hlt at 0x21 (offsets 7-8)
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, // nop x8         (offsets 9-16)
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, // nop x8         (offsets 17-24)
        0x77, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // data 0x77      (offset 0x19)
        0xF4                                            // hlt                  (offset 0x21)
    };
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
    CHECK_EQ(state.gpr[0], 0x77ull);
}

TEST(SimpleCpu, ByteMovesRespectByteGranularity) {
    Guest guest;
    // Fill [rsi] with 0xFF..FF via a 64-bit store, overwrite only the low
    // byte with 0x41 via a byte store; the u64 reload proves granularity.
    const std::vector<u8> program = {
        0x48, 0xBE, 0x00, 0x10, 0x00, 0x81, 0x00, 0x00, 0x00, 0x00, // mov rsi, 0x81001000
        0x48, 0xB8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, // mov rax, -1
        0x48, 0x89, 0x06,                                           // mov [rsi], rax
        0xB8, 0x41, 0x00, 0x00, 0x00,                               // mov eax, 0x41
        0x88, 0x06,                                                 // mov [rsi], al (byte)
        0x48, 0x8B, 0x06,                                           // mov rax, [rsi]
        0xF4};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 20);

    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
    CHECK_EQ(state.gpr[0], 0xFFFFFFFFFFFFFF41ull);
}

TEST(SimpleCpu, TestAndSetccDriveFlagsAndBytes) {
    Guest guest;
    // test rax, rax with rax=0 -> ZF=1; sete al -> 1.
    const std::vector<u8> zero_program = {0x48, 0x85, 0xC0, 0x0F, 0x94, 0xC0, 0xF4};
    guest.load(zero_program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);
    CHECK_EQ(state.gpr[0], 1ull);
    CHECK_TRUE(state.rflags & (1u << 6));
    CHECK_FALSE(guest.cpu.fault().occurred);

    // mov eax, 5; test rax, rax; setne al -> 1 (ZF clear).
    const std::vector<u8> nonzero_program = {0xB8, 0x05, 0x00, 0x00, 0x00, 0x48,
                                             0x85, 0xC0, 0x0F, 0x95, 0xC0, 0xF4};
    guest.load(nonzero_program, guest.code_base);
    cpu::CoreState state2 = guest.start(guest.code_base);
    guest.cpu.step(state2, 10);
    CHECK_EQ(state2.gpr[0], 1ull);
    CHECK_FALSE(state2.rflags & (1u << 6));
}

TEST(SimpleCpu, ImulAndMovsxdSignExtension) {
    Guest guest;
    // mov eax, 14; imul rax, rax, 3 -> 42; mov ecx, 6; imul rcx, rcx, 7 -> 42;
    // movsxd rdx, rcx -> 42; hlt
    const std::vector<u8> program = {0xB8, 0x0E, 0x00, 0x00, 0x00,       // mov eax, 14
                                     0x69, 0xC0, 0x03, 0x00, 0x00, 0x00, // imul rax, rax, 3
                                     0xB9, 0x06, 0x00, 0x00, 0x00,       // mov ecx, 6
                                     0x6B, 0xC9, 0x07,                   // imul rcx, rcx, 7
                                     0x48, 0x63, 0xD1,                   // movsxd rdx, rcx
                                     0xF4};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
    CHECK_EQ(state.gpr[0], 42ull); // rax
    CHECK_EQ(state.gpr[1], 42ull); // rcx
    CHECK_EQ(state.gpr[2], 42ull); // rdx via movsxd
}

TEST(SimpleCpu, XchgCdqAndPushImmediates) {
    Guest guest;
    // mov eax, 42; cdq -> rdx=0; xchg rdx, rax; push 5; pop rax -> rax=5;
    // mov eax, -1; cdq -> rdx = sign of the 32-bit eax = all ones; hlt
    const std::vector<u8> program = {0xB8, 0x2A, 0x00, 0x00, 0x00, // mov eax, 42
                                     0x99,                         // cdq
                                     0x48, 0x87, 0xC2,             // xchg rdx, rax
                                     0x6A, 0x05,                   // push 5
                                     0x58,                         // pop rax
                                     0xB8, 0xFF, 0xFF, 0xFF, 0xFF, // mov eax, -1 (zero-extended)
                                     0x99,                         // cdq
                                     0xF4};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 20);

    CHECK_TRUE(state.halted);
    CHECK_FALSE(guest.cpu.fault().occurred);
    CHECK_EQ(state.gpr[0], 0xFFFFFFFFull);         // eax = -1 zero-extended
    CHECK_EQ(state.gpr[2], 0xFFFFFFFFFFFFFFFFull); // cdq signs from 32-bit eax
    CHECK_EQ(state.gpr[4], guest.stack_top);       // push/pop balanced
}

TEST(SimpleCpu, SibAddressingFaultsCleanly) {
    Guest guest;
    // add rax, [rcx + rax*1] — ModRM rm=100 selects a SIB byte, which the
    // v0.3.0 subset does not decode yet; the core must fault, not crash.
    const std::vector<u8> program = {0x48, 0x01, 0x04, 0x05};
    guest.load(program, guest.code_base);
    cpu::CoreState state = guest.start(guest.code_base);
    guest.cpu.step(state, 10);

    CHECK_TRUE(state.halted);
    CHECK_TRUE(guest.cpu.fault().occurred);
    CHECK_TRUE(guest.cpu.fault().reason.find("SIB") != std::string::npos);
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