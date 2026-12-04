// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A minimal but real x86-64 interpreter behind the ICpu contract.
//
// SCOPE (v0.2.0): a documented instruction subset with register-only
// addressing (ModRM mod=3). Every guest instruction fetch/read/write goes
// through AddressSpace, so page protections and unmapped-memory faults are
// enforced exactly like a real MMU would. This is the reference execution
// path the future JIT will be validated against (see docs/ROADMAP.md, M2).
//
// Supported ISA (little-endian, REX-prefixed where noted):
//   0x90        NOP
//   0xF4        HLT
//   0xCC        INT3            -> treated as a fault (debug trap not implemented)
//   0x50+r      PUSH r64        (REX.B extends to r8..r15)
//   0x58+r      POP  r64        (REX.B extends to r8..r15)
//   REX.W B8+r  MOV   r64, imm64
//   B8+r        MOV   r32, imm32 (zero-extends into the 64-bit register)
//   REX.W C7/0  MOV   r64, imm32 (sign-extended)
//   REX.W 01/0  ADD   r64, r64   (dst = r/m, src = reg; sets ZF)
//   REX.W 29/0  SUB   r64, r64   (sets ZF)
//   REX.W 31/0  XOR   r64, r64   (sets ZF)
//   REX.W 89/0  MOV   r64, r64   (dst = r/m)
//   REX.W 8B/0  MOV   r64, r64   (dst = reg)
//   REX.W 83/7  CMP   r64, imm8  (sign-extended; sets ZF, no writeback)
//   REX.W FF/0  INC   r64        (sets ZF)
//   0xEB        JMP   rel8
//   0xE9        JMP   rel32
//   0xE8        CALL  rel32      (pushes the return address)
//   0xC3        RET
//   0x74 / 0x75 JZ / JNZ rel8    (ZF flag, bit 6 of rflags)
//
// Flags: only ZF (bit 6) is modeled so far. CF/OF/SF arrive with the full
// decode-table milestone.
//
// Faults (unmapped/protected guest access, unsupported opcode, non-register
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
    bool fetch_byte(CoreState &state, u8 &out);

    // Decodes a ModRM byte in register form (mod=3) into reg/rm indices
    // including REX extensions. Fails (and faults) otherwise.
    bool decode_modrm(CoreState &state, u8 rex, u8 &reg_field, u8 &reg_idx, u8 &rm_idx);

    bool execute(CoreState &state, u8 opcode, u8 rex);

    void record_fault(CoreState &state, u8 opcode, const std::string &reason);
    static void set_zf(CoreState &state, u64 result);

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