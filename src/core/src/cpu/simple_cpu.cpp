// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/cpu/simple_cpu.h"

#include "ps5emu/core/log.h"

namespace ps5emu::core::cpu {

namespace {

// ZF lives in bit 6 of rflags, SF in bit 7 (x86 EFLAGS layout).
constexpr u32 kFlagZero = 1u << 6;
constexpr u32 kFlagSign = 1u << 7;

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
             << std::dec << ", ModRM register + memory addressing subset)";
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
    // Sets ZF and SF from a 64-bit result. SF is needed for signed SETcc
    // forms; CF/OF arrive with the full decode-table milestone.
    state.rflags &= ~(kFlagZero | kFlagSign);
    if (result == 0) {
        state.rflags |= kFlagZero;
    }
    if ((result >> 63) & 1) {
        state.rflags |= kFlagSign;
    }
}

bool SimpleCpu::decode_operand(CoreState &state, u8 rex, ModRmOperand &out) {
    u8 modrm = 0;
    if (!fetch_byte(state, modrm)) {
        return false;
    }
    const u8 mod = (modrm >> 6) & 0x3;
    const u8 rm_field = modrm & 0x7;
    out.reg_field = (modrm >> 3) & 0x7;
    out.reg_idx = extend_index(out.reg_field, rex, kRexR);
    out.rm_idx = extend_index(rm_field, rex, kRexB);

    if (mod == 3) {
        out.is_register = true;
        return true;
    }
    if (rm_field == 4) {
        // rm=100 selects a SIB byte; decoding it lands with the full
        // decode-table milestone (roadmap M2). Fault cleanly instead.
        record_fault(state, modrm, "SIB byte addressing not supported yet (roadmap M2)");
        return false;
    }

    // Displacement: mod=1 -> disp8; mod=2 -> disp32; mod=0 with rm=101 ->
    // RIP-relative disp32.
    u64 displacement = 0;
    if (mod == 1) {
        u8 disp8 = 0;
        if (!fetch_byte(state, disp8)) {
            return false;
        }
        displacement = sign_extend(static_cast<i8>(disp8));
    } else if (mod == 2 || rm_field == 5) {
        u32 disp32 = 0;
        if (!read_guest<u32>(state.rip, disp32)) {
            record_fault(state, modrm, "guest displacement fetch fault");
            return false;
        }
        state.rip += 4;
        displacement = sign_extend(static_cast<i32>(disp32));
    }

    out.is_register = false;
    if (mod == 0 && rm_field == 5) {
        // RIP-relative: the base is the post-instruction RIP — already
        // advanced past the ModRM and displacement bytes by the fetches.
        out.address = state.rip + displacement;
    } else {
        out.address = state.gpr[out.rm_idx] + displacement;
    }
    return true;
}

bool SimpleCpu::read_rm64(CoreState &state, const ModRmOperand &op, u64 &out) {
    if (op.is_register) {
        out = state.gpr[op.rm_idx];
        return true;
    }
    return read_guest<u64>(op.address, out);
}

bool SimpleCpu::write_rm64(CoreState &state, const ModRmOperand &op, u64 value) {
    if (op.is_register) {
        state.gpr[op.rm_idx] = value;
        return true;
    }
    return write_guest<u64>(op.address, value);
}

bool SimpleCpu::read_rm8(CoreState &state, const ModRmOperand &op, u8 &out) {
    if (op.is_register) {
        out = static_cast<u8>(state.gpr[op.rm_idx]);
        return true;
    }
    return read_guest<u8>(op.address, out);
}

bool SimpleCpu::write_rm8(CoreState &state, const ModRmOperand &op, u8 value) {
    if (op.is_register) {
        // 8-bit register writes preserve the upper 56 bits (x86 semantics).
        state.gpr[op.rm_idx] = (state.gpr[op.rm_idx] & ~0xFFull) | value;
        return true;
    }
    return write_guest<u8>(op.address, value);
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
        if (opcode == 0x0F) { // two-byte opcode map
            if (!fetch_byte(state, opcode)) {
                break;
            }
            if (!execute_two_byte(state, opcode, rex)) {
                break;
            }
        } else if (!execute(state, opcode, rex)) {
            break; // fault recorded, core halted
        }
        ++retired;
    }
    state.instructions_retired += retired;
    return retired;
}

bool SimpleCpu::execute(CoreState &state, u8 opcode, u8 rex) {
    // Shared stack push (PUSH r64, PUSH imm, CALL all funnel through this).
    auto push64 = [&](u64 value, const char *what) -> bool {
        const u64 rsp = state.gpr[kRspIndex] - 8;
        if (!write_guest<u64>(rsp, value)) {
            record_fault(state, opcode, std::string("guest stack write fault (") + what + ")");
            return false;
        }
        state.gpr[kRspIndex] = rsp;
        return true;
    };

    // --- Range opcodes (no ModRM) ------------------------------------------
    if (opcode >= 0x50 && opcode <= 0x57) { // PUSH r64
        const u8 index = extend_index(opcode & 0x07, rex, kRexB);
        return push64(state.gpr[index], "PUSH");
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

    // --- Single-byte opcodes that complete without ModRM ---------------------
    switch (opcode) {
    case 0x90: // NOP
        return true;

    case 0xF4: // HLT
        state.halted = true;
        return true;

    case 0xCC: // INT3 — debug traps are a later milestone
        record_fault(state, opcode, "INT3 (debug trap) not implemented");
        return false;

    case 0x68: { // PUSH imm32 (sign-extended to 64 bits)
        u32 imm = 0;
        if (!read_guest<u32>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (push imm32)");
            return false;
        }
        state.rip += 4;
        return push64(sign_extend(static_cast<i32>(imm)), "PUSH imm32");
    }
    case 0x6A: { // PUSH imm8 (sign-extended)
        u8 imm = 0;
        if (!read_guest<u8>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (push imm8)");
            return false;
        }
        state.rip += 1;
        return push64(sign_extend(static_cast<i8>(imm)), "PUSH imm8");
    }
    case 0x98: // CWDE — sign-extend the low 32 bits into rax
        state.gpr[0] = sign_extend(static_cast<i32>(static_cast<u32>(state.gpr[0])));
        return true;

    case 0x99: // CDQ — sign-extend eax into rdx (the EDX:EAX idiom)
        state.gpr[2] = (static_cast<i32>(static_cast<u32>(state.gpr[0])) < 0) ? ~0ull : 0ull;
        return true;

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
            if (!push64(state.rip, "CALL")) {
                return false;
            }
        }
        state.rip = target;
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
        break; // falls through to the ModRM section below
    }

    // --- ModRM opcodes: decode once, then execute ----------------------------
    ModRmOperand op{};
    if (!decode_operand(state, rex, op)) {
        return false;
    }

    switch (opcode) {
    case 0x01: { // ADD r/m64, r64
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (ADD)");
            return false;
        }
        const u64 result = lhs + state.gpr[op.reg_idx];
        if (!write_rm64(state, op, result)) {
            record_fault(state, opcode, "guest memory write fault (ADD)");
            return false;
        }
        set_zf(state, result);
        return true;
    }
    case 0x29: { // SUB r/m64, r64
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (SUB)");
            return false;
        }
        const u64 result = lhs - state.gpr[op.reg_idx];
        if (!write_rm64(state, op, result)) {
            record_fault(state, opcode, "guest memory write fault (SUB)");
            return false;
        }
        set_zf(state, result);
        return true;
    }
    case 0x31: { // XOR r/m64, r64
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (XOR)");
            return false;
        }
        const u64 result = lhs ^ state.gpr[op.reg_idx];
        if (!write_rm64(state, op, result)) {
            record_fault(state, opcode, "guest memory write fault (XOR)");
            return false;
        }
        set_zf(state, result);
        return true;
    }
    case 0x89: // MOV r/m64, r64
        if (!write_rm64(state, op, state.gpr[op.reg_idx])) {
            record_fault(state, opcode, "guest memory write fault (MOV r/m, r)");
            return false;
        }
        return true;
    case 0x8B: { // MOV r64, r/m64
        u64 value = 0;
        if (!read_rm64(state, op, value)) {
            record_fault(state, opcode, "guest memory read fault (MOV r, r/m)");
            return false;
        }
        state.gpr[op.reg_idx] = value;
        return true;
    }
    case 0x88: // MOV r/m8, r8
        if (!write_rm8(state, op, static_cast<u8>(state.gpr[op.reg_idx]))) {
            record_fault(state, opcode, "guest write fault (MOV r/m8, r8)");
            return false;
        }
        return true;
    case 0x8A: { // MOV r8, r/m8
        u8 value = 0;
        if (!read_rm8(state, op, value)) {
            record_fault(state, opcode, "guest read fault (MOV r8, r/m8)");
            return false;
        }
        state.gpr[op.reg_idx] = (state.gpr[op.reg_idx] & ~0xFFull) | value;
        return true;
    }
    case 0x84: { // TEST r/m8, r8 — byte flags: ZF from result, SF from bit 7
        u8 lhs = 0;
        if (!read_rm8(state, op, lhs)) {
            record_fault(state, opcode, "guest read fault (TEST r/m8, r8)");
            return false;
        }
        const u8 result = static_cast<u8>(lhs & static_cast<u8>(state.gpr[op.reg_idx]));
        state.rflags &= ~(kFlagZero | kFlagSign);
        if (result == 0) {
            state.rflags |= kFlagZero;
        }
        if ((result & 0x80) != 0) {
            state.rflags |= kFlagSign;
        }
        return true;
    }
    case 0x85: { // TEST r/m64, r64
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (TEST r/m, r)");
            return false;
        }
        set_zf(state, lhs & state.gpr[op.reg_idx]);
        return true;
    }
    case 0x86: { // XCHG r/m8, r8
        u8 lhs = 0;
        if (!read_rm8(state, op, lhs)) {
            record_fault(state, opcode, "guest read fault (XCHG r/m8, r8)");
            return false;
        }
        const u8 rhs = static_cast<u8>(state.gpr[op.reg_idx]);
        if (!write_rm8(state, op, rhs)) {
            record_fault(state, opcode, "guest write fault (XCHG r/m8, r8)");
            return false;
        }
        state.gpr[op.reg_idx] = (state.gpr[op.reg_idx] & ~0xFFull) | lhs;
        return true;
    }
    case 0x87: { // XCHG r/m64, r64
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (XCHG r/m, r)");
            return false;
        }
        const u64 rhs = state.gpr[op.reg_idx];
        if (!write_rm64(state, op, rhs)) {
            record_fault(state, opcode, "guest memory write fault (XCHG r/m, r)");
            return false;
        }
        state.gpr[op.reg_idx] = lhs;
        return true;
    }
    case 0x63: { // MOVSXD r64, r/m32 — sign-extend the 32-bit source
        u64 source = 0;
        if (!read_rm64(state, op, source)) {
            record_fault(state, opcode, "guest memory read fault (MOVSXD)");
            return false;
        }
        state.gpr[op.reg_idx] = sign_extend(static_cast<i32>(static_cast<u32>(source)));
        return true;
    }
    case 0x69: { // IMUL r64, r/m64, imm32
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (IMUL imm32)");
            return false;
        }
        u32 imm = 0;
        if (!read_guest<u32>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (imul imm32)");
            return false;
        }
        state.rip += 4;
        state.gpr[op.reg_idx] = lhs * sign_extend(static_cast<i32>(imm));
        return true;
    }
    case 0x6B: { // IMUL r64, r/m64, imm8
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (IMUL imm8)");
            return false;
        }
        u8 imm = 0;
        if (!read_guest<u8>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (imul imm8)");
            return false;
        }
        state.rip += 1;
        state.gpr[op.reg_idx] = lhs * sign_extend(static_cast<i8>(imm));
        return true;
    }
    case 0xC7: { // MOV r/m64, imm32 (sign-extended)
        if (op.reg_field != 0) {
            record_fault(state, opcode, "C7 /0 required for MOV imm32");
            return false;
        }
        u32 imm = 0;
        if (!read_guest<u32>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (mov r/m, imm32)");
            return false;
        }
        state.rip += 4;
        if (!write_rm64(state, op, sign_extend(static_cast<i32>(imm)))) {
            record_fault(state, opcode, "guest memory write fault (MOV r/m, imm32)");
            return false;
        }
        return true;
    }
    case 0x83: { // CMP r/m64, imm8
        if (op.reg_field != 7) {
            record_fault(state, opcode, "83 /7 required for CMP imm8");
            return false;
        }
        u8 imm = 0;
        if (!read_guest<u8>(state.rip, imm)) {
            record_fault(state, opcode, "guest immediate fetch fault (cmp imm8)");
            return false;
        }
        state.rip += 1;
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (CMP)");
            return false;
        }
        set_zf(state, lhs - sign_extend(static_cast<i8>(imm)));
        return true;
    }
    case 0xFF: { // group — only /0 (INC) for now
        if (op.reg_field != 0) {
            record_fault(state, opcode, "FF /0 (INC) is the only supported group member so far");
            return false;
        }
        u64 lhs = 0;
        if (!read_rm64(state, op, lhs)) {
            record_fault(state, opcode, "guest memory read fault (INC)");
            return false;
        }
        const u64 result = lhs + 1;
        if (!write_rm64(state, op, result)) {
            record_fault(state, opcode, "guest memory write fault (INC)");
            return false;
        }
        set_zf(state, result);
        return true;
    }
    default:
        record_fault(state, opcode,
                     "unsupported opcode — ISA subset is documented in simple_cpu.h (roadmap M2 "
                     "expands it)");
        return false;
    }
}

bool SimpleCpu::execute_two_byte(CoreState &state, u8 opcode, u8 rex) {
    switch (opcode) {
    case 0xB6: { // MOVZX r64, r/m8
        ModRmOperand op{};
        if (!decode_operand(state, rex, op)) {
            return false;
        }
        u8 value = 0;
        if (!read_rm8(state, op, value)) {
            record_fault(state, opcode, "guest memory read fault (MOVZX r/m8)");
            return false;
        }
        state.gpr[op.reg_idx] = value;
        return true;
    }
    case 0x94:   // SETE r/m8   (ZF)
    case 0x95:   // SETNE r/m8  (!ZF)
    case 0x9C:   // SETL r/m8   (SF != ZF, signed)
    case 0x9E: { // SETLE r/m8 (ZF || SF != ZF, signed)
        ModRmOperand op{};
        if (!decode_operand(state, rex, op)) {
            return false;
        }
        const bool zf = (state.rflags & kFlagZero) != 0;
        const bool sf = (state.rflags & kFlagSign) != 0;
        bool taken = false;
        switch (opcode) {
        case 0x94:
            taken = zf;
            break;
        case 0x95:
            taken = !zf;
            break;
        case 0x9C:
            taken = sf != zf;
            break;
        default:
            taken = zf || (sf != zf);
            break;
        }
        if (!write_rm8(state, op, taken ? 1 : 0)) {
            record_fault(state, opcode, "guest memory write fault (SETcc r/m8)");
            return false;
        }
        return true;
    }
    default:
        record_fault(state, opcode,
                     "unsupported 0x0F two-byte opcode — subset is documented in simple_cpu.h");
        return false;
    }
}

} // namespace ps5emu::core::cpu