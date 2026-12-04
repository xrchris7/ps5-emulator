// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/cpu/simple_cpu.h"

#include "ps5emu/core/log.h"

namespace ps5emu::core::cpu {

namespace {

// ZF lives in bit 6 of rflags (x86 EFLAGS layout).
constexpr u32 kFlagZero = 1u << 6;

// Stack pointer: x86-64 register order is rax(0) rcx(1) rdx(2) rbx(3)
// rsp(4) rbp(5) rsi(6) rdi(7) ... — RSP is index 4 and cannot be REX-extended
// for stack operations.
constexpr u8 kRspIndex = 4;

// REX prefix bit positions (0x48 = REX.W).
constexpr u8 kRexB = 1u << 0;
constexpr u8 kRexR = 1u << 1;
constexpr u8 kRexW = 1u << 3;

u8 extend_index(u8 index, u8 rex, u8 rex_bit) {
    return static_cast<u8>(index | ((rex & rex_bit) ? 8 : 0));
}

u64 sign_extend(i32 value) {
    return static_cast<u64>(static_cast<i64>(value));
}

u64 sign_extend(i8 value) {
    return static_cast<u64>(static_cast<i64>(value));
}

} // namespace

SimpleCpu::SimpleCpu(AddressSpace &space) : space_(&space) {}

bool SimpleCpu::initialize(const CpuConfig &config) {
    fault_ = FaultInfo{};
    LOG_INFO << name() << " initialized (entry point 0x" << std::hex << config.entry_point
             << std::dec << ", register-only ISA subset)";
    return true;
}

bool SimpleCpu::fetch_byte(CoreState &state, u8 &out) {
    u8 value = 0;
    last_fetch_ = state.rip;
    if (!read_guest<u8>(state.rip, value)) {
        record_fault(state, 0, "guest fetch fault (unmapped or protected memory)");
        return false;
    }
    out = value;
    state.rip += 1;
    return true;
}

void SimpleCpu::record_fault(CoreState &state, u8 opcode, const std::string &reason) {
    fault_ = FaultInfo{true, last_fetch_, opcode, reason};
    LOG_ERROR << name() << ": " << reason << " (opcode 0x" << std::hex << static_cast<int>(opcode)
              << " at rip 0x" << last_fetch_ << std::dec << ")";
    state.halted = true;
}

void SimpleCpu::set_zf(CoreState &state, u64 result) {
    if (result == 0) {
        state.rflags |= kFlagZero;
    } else {
        state.rflags &= ~kFlagZero;
    }
}

bool SimpleCpu::decode_modrm(CoreState &state, u8 rex, u8 &reg_field, u8 &reg_idx, u8 &rm_idx) {
    u8 modrm = 0;
    if (!fetch_byte(state, modrm)) {
        return false;
    }
    const u8 mod = (modrm >> 6) & 0x3;
    if (mod != 3) {
        record_fault(state, modrm,
                     "non-register addressing (mod=" + std::to_string(mod) +
                         ") — v0.2.0 supports register form only");
        return false;
    }
    reg_field = (modrm >> 3) & 0x7;
    reg_idx = extend_index(reg_field, rex, kRexR);
    rm_idx = extend_index(modrm & 0x7, rex, kRexB);
    return true;
}

u64 SimpleCpu::step(CoreState &state, u64 max_instructions) {
    u64 retired = 0;
    while (!state.halted && retired < max_instructions) {
        u8 rex = 0;
        u8 opcode = 0;
        if (!fetch_byte(state, opcode)) {
            break; // fault recorded, core halted
        }
        if (opcode >= 0x40 && opcode <= 0x4F) { // REX prefix
            rex = opcode;
            if (!fetch_byte(state, opcode)) {
                break;
            }
        }
        if (!execute(state, opcode, rex)) {
            break; // fault recorded, core halted
        }
        ++retired;
    }
    state.instructions_retired += retired;
    return retired;
}

bool SimpleCpu::execute(CoreState &state, u8 opcode, u8 rex) {
    // --- Range opcodes ------------------------------------------------------
    if (opcode >= 0x50 && opcode <= 0x57) { // PUSH r64
        const u8 index = extend_index(opcode & 0x0F, rex, kRexB);
        const u64 value = state.gpr[index];
        u64 rsp = state.gpr[kRspIndex] - 8;
        if (!write_guest<u64>(rsp, value)) {
            record_fault(state, opcode, "guest stack write fault (PUSH)");
            return false;
        }
        state.gpr[kRspIndex] = rsp;
        return true;
    }
    if (opcode >= 0x58 && opcode <= 0x5F) { // POP r64
        // 0x58+r spans eight opcodes: register index is the low 3 bits.
        const u8 index = extend_index(opcode & 0x07, rex, kRexB);
        const u64 rsp = state.gpr[kRspIndex];
        u64 value = 0;
        if (!read_guest<u64>(rsp, value)) {
            record_fault(state, opcode, "guest stack read fault (POP)");
            return false;
        }
        state.gpr[index] = value;
        state.gpr[kRspIndex] = rsp + 8;
        return true;
    }
    if (opcode >= 0xB8 && opcode <= 0xBF) { // MOV r64, imm64 | MOV r32, imm32
        // B8+r spans only eight opcodes: the register index is the low 3 bits
        // (REX.B extends into r8..r15).
        const u8 index = extend_index(opcode & 0x07, rex, kRexB);
        if (rex & kRexW) {
            u64 imm = 0;
            if (!read_guest<u64>(state.rip, imm)) {
                record_fault(state, opcode, "guest immediate fetch fault (mov r64, imm64)");
                return false;
            }
            state.rip += 8;
            state.gpr[index] = imm;
        } else {
            u32 imm = 0;
            if (!read_guest<u32>(state.rip, imm)) {
                record_fault(state, opcode, "guest immediate fetch fault (mov r32, imm32)");
                return false;
            }
            state.rip += 4;
            state.gpr[index] = imm; // writes to 32-bit regs zero-extend
        }
        return true;
    }

    // --- Exact opcodes --------------------------------------------------------
    u8 reg_field = 0;
    u8 reg_idx = 0;
    u8 rm_idx = 0;

    switch (opcode) {
    case 0x90: // NOP
        return true;

    case 0xF4: // HLT
        state.halted = true;
        return true;

    case 0xCC: // INT3 — debug traps are a later milestone
        record_fault(state, opcode, "INT3 (debug trap) not implemented");
        return false;

    case 0x01: // ADD r/m64, r64
    case 0x29: // SUB r/m64, r64
    case 0x31: // XOR r/m64, r64
    case 0x89: // MOV r/m64, r64
    case 0x8B: // MOV r64, r/m64
    case 0xC7: // MOV r/m64, imm32
    case 0x83: // CMP r/m64, imm8
    case 0xFF: // group: INC r/m64 (/0)
        if (!decode_modrm(state, rex, reg_field, reg_idx, rm_idx)) {
            return false;
        }
        break;

    case 0xEB:   // JMP rel8
    case 0x74:   // JZ rel8
    case 0x75: { // JNZ rel8
        u8 rel = 0;
        if (!read_guest<u8>(state.rip, rel)) {
            record_fault(state, opcode, "guest branch displacement fetch fault");
            return false;
        }
        state.rip += 1;
        const u64 target = state.rip + sign_extend(static_cast<i8>(rel));
        if (opcode == 0xEB) {
            state.rip = target;
        } else if (opcode == 0x74) {
            if (state.rflags & kFlagZero) {
                state.rip = target;
            }
        } else if (!(state.rflags & kFlagZero)) {
            state.rip = target;
        }
        return true;
    }

    case 0xE9:   // JMP rel32
    case 0xE8: { // CALL rel32
        u32 rel = 0;
        if (!read_guest<u32>(state.rip, rel)) {
            record_fault(state, opcode, "guest branch displacement fetch fault");
            return false;
        }
        state.rip += 4;
        const u64 target = state.rip + sign_extend(static_cast<i32>(rel));
        if (opcode == 0xE8) {
            const u64 return_address = state.rip;
            u64 rsp = state.gpr[kRspIndex] - 8;
            if (!write_guest<u64>(rsp, return_address)) {
                record_fault(state, opcode, "guest stack write fault (CALL)");
                return false;
            }
            state.gpr[kRspIndex] = rsp;
        }
        state.rip = target;
        return true;
    }

    case 0xC3: // RET
        [[fallthrough]];
    default:
        break;
    }

    switch (opcode) {
    case 0x01: { // ADD
        const u64 result = state.gpr[rm_idx] + state.gpr[reg_idx];
        state.gpr[rm_idx] = result;
        set_zf(state, result);
        return true;
    }
    case 0x29: { // SUB
        const u64 result = state.gpr[rm_idx] - state.gpr[reg_idx];
        state.gpr[rm_idx] = result;
        set_zf(state, result);
        return true;
    }
    case 0x31: { // XOR
        const u64 result = state.gpr[rm_idx] ^ state.gpr[reg_idx];
        state.gpr[rm_idx] = result;
        set_zf(state, result);
        return true;
    }
    case 0x89: // MOV r/m64, r64
        state.gpr[rm_idx] = state.gpr[reg_idx];
        return true;
    case 0x8B: // MOV r64, r/m64
        state.gpr[reg_idx] = state.gpr[rm_idx];
        return true;
    case 0xC7: { // MOV r/m64, imm32
        if (reg_field != 0) {
            record_fault(state, opcode, "C7 /0 required for MOV imm32");
            return false;
        }
        u32 imm = 0;
        if (!read_guest<u32>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (mov r64, imm32)");
            return false;
        }
        state.rip += 4;
        state.gpr[rm_idx] = sign_extend(static_cast<i32>(imm));
        return true;
    }
    case 0x83: { // CMP r/m64, imm8
        if (reg_field != 7) {
            record_fault(state, opcode, "83 /7 required for CMP imm8");
            return false;
        }
        u8 imm = 0;
        if (!read_guest<u8>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (cmp imm8)");
            return false;
        }
        state.rip += 1;
        set_zf(state, state.gpr[rm_idx] - sign_extend(static_cast<i8>(imm)));
        return true;
    }
    case 0xFF: { // group — only /0 (INC) for now
        if (reg_field != 0) {
            record_fault(state, opcode, "FF /0 (INC) is the only supported group member so far");
            return false;
        }
        const u64 result = state.gpr[rm_idx] + 1;
        state.gpr[rm_idx] = result;
        set_zf(state, result);
        return true;
    }
    case 0xC3: { // RET
        const u64 rsp = state.gpr[kRspIndex];
        u64 return_address = 0;
        if (!read_guest<u64>(rsp, return_address)) {
            record_fault(state, opcode, "guest stack read fault (RET)");
            return false;
        }
        state.gpr[kRspIndex] = rsp + 8;
        state.rip = return_address;
        return true;
    }
    default:
        record_fault(state, opcode,
                     "unsupported opcode — ISA subset is documented in simple_cpu.h (roadmap M2 "
                     "expands it)");
        return false;
    }
}

} // namespace ps5emu::core::cpu