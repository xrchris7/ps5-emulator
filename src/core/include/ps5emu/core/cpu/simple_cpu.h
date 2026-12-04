// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A minimal but real x86-64 interpreter behind the ICpu contract.
//
// SCOPE (v0.3.0): a documented instruction subset with register AND memory
// addressing — ModRM mod=0/1/2/3 with disp8/disp32 and RIP-relative forms
// (SIB addressing faults cleanly; it lands with the full decode-table
// milestone). Every guest instruction fetch/read/write goes through
// AddressSpace, so page protections and unmapped-memory faults are enforced
// exactly like a real MMU would. This is the reference execution path a
// future JIT will be validated against (see docs/ROADMAP.md, M2, and
// docs/RESEARCH.md section 3 for why an interpreter stays in the stack).
//
// Supported ISA (little-endian, REX-prefixed where noted; r/m operands may
// be registers or memory unless marked reg-only):
//   0x90        NOP
//   0xF4        HLT
//   0xCC        INT3            -> treated as a fault (debug trap not implemented)
//   0x50+r      PUSH r64        (REX.B extends to r8..r15)
//   0x58+r      POP  r64        (REX.B extends to r8..r15)
//   0x68/0x6A   PUSH imm32 / imm8 (sign-extended to 64 bits)
//   REX.W B8+r  MOV   r64, imm64
//   B8+r        MOV   r32, imm32 (zero-extends into the 64-bit register)
//   0x88/0x8A   MOV   r/m8, r8 / r8, r/m8   (byte moves; 8-bit register
//                                            writes preserve the upper bits)
//   0x84/0x85   TEST  r/m8, r8 / r/m64, r64 (byte form sets ZF+SF from the
//                                            byte result; 64-bit sets ZF+SF)
//   0x86/0x87   XCHG  r/m8, r8 / r/m64, r64
//   0x63        MOVSXD r64, r/m32           (sign-extends 32 -> 64 bits)
//   0x69/0x6B   IMUL  r64, r/m64, imm32 / imm8
//   0x98/0x99   CWDE / CDQ  (sign-extend EAX into RAX / into RDX)
//   REX.W C7/0  MOV   r64, imm32 (sign-extended)
//   REX.W 01/0  ADD   r64, r64   (dst = r/m; sets ZF+SF)
//   REX.W 29/0  SUB   r64, r64   (sets ZF+SF)
//   REX.W 31/0  XOR   r64, r64   (sets ZF+SF)
//   REX.W 89/0  MOV   r64, r64   (dst = r/m)
//   REX.W 8B/0  MOV   r64, r64   (dst = reg)
//   REX.W 83/7  CMP   r64, imm8  (sign-extended; sets ZF+SF, no writeback)
//   REX.W FF/0  INC   r64        (sets ZF+SF)
//   0x0F B6     MOVZX r64, r/m8
//   0x0F 94/95/9C/9E  SETE / SETNE / SETL / SETLE  r/m8 (from ZF/SF)
//   0xEB        JMP   rel8
//   0xE9        JMP   rel32
//   0xE8        CALL  rel32      (pushes the return address)
//   0xC3        RET
//   0x74 / 0x75 JZ / JNZ rel8    (ZF flag, bit 6 of rflags)
//
// Flags: ZF (bit 6) and SF (bit 7) are modeled. CF/OF arrive with the full
// decode-table milestone.
//
// Not yet: SIB addressing, REX.X, string ops, locked ops, SIMD, syscalls.
// Faults (unmapped/protected guest access, unsupported opcode, SIB
// addressing) are recorded in FaultInfo and halt the core — never crash the
// host process.
#pragma once

#include "ps5emu/core/cpu/cpu.h"
#include "ps5emu/core/memory/address_space.h"

#include <string>
#include <string_view>

namespace ps5emu::core::cpu {

// Why (and where) the core stopped on a fault.
struct FaultInfo {
    bool occurred = false;
    VAddr address = 0; // guest address involved (fetch address on faults)
    u8 opcode = 0;
    std::string reason;
};

class SimpleCpu final : public ICpu {
public:
    explicit SimpleCpu(AddressSpace &space);

    [[nodiscard]] std::string_view name() const override { return "simple-interpreter"; }

    bool initialize(const CpuConfig &config) override;

    // Executes guest instructions until halted, faulted, or max_instructions
    // retire. Returns the number retired. state.instructions_retired is
    // updated cumulatively.
    u64 step(CoreState &state, u64 max_instructions) override;

    void request_halt(CoreState &state) override { state.halted = true; }

    [[nodiscard]] const FaultInfo &fault() const { return fault_; }

private:
    // A decoded ModRM operand: either a register (mod=3) or a memory
    // effective address ([rm+disp], RIP-relative). SIB addressing is not
    // supported yet and faults cleanly.
    struct ModRmOperand {
        u8 reg_field = 0; // modrm.reg — the "/digit" for group opcodes
        u8 reg_idx = 0;   // reg field extended by REX.R
        u8 rm_idx = 0;    // r/m field extended by REX.B
        bool is_register = true;
        VAddr address = 0; // effective address when !is_register
    };

    bool fetch_byte(CoreState &state, u8 &out);
    bool decode_operand(CoreState &state, u8 rex, ModRmOperand &out);

    // r/m accessors: the register form touches CoreState, the memory form
    // goes through AddressSpace (protections and mapping enforced).
    bool read_rm64(CoreState &state, const ModRmOperand &op, u64 &out);
    bool write_rm64(CoreState &state, const ModRmOperand &op, u64 value);
    bool read_rm8(CoreState &state, const ModRmOperand &op, u8 &out);
    bool write_rm8(CoreState &state, const ModRmOperand &op, u8 value);

    bool execute(CoreState &state, u8 opcode, u8 rex);
    bool execute_two_byte(CoreState &state, u8 opcode, u8 rex); // after 0x0F

    void record_fault(CoreState &state, u8 opcode, const std::string &reason);
    static void set_zf(CoreState &state, u64 result); // sets ZF and SF

    template <typename T> [[nodiscard]] bool read_guest(VAddr addr, T &out) const {
        return space_->read<T>(addr, out);
    }

    template <typename T> bool write_guest(VAddr addr, T value) {
        return space_->write<T>(addr, value);
    }

    AddressSpace *space_ = nullptr;
    FaultInfo fault_{};
    VAddr last_fetch_ = 0;
};

} // namespace ps5emu::core::cpu