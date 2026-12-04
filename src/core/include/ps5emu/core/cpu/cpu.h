// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// CPU subsystem scaffolding for the PS5's AMD Zen 2-based x86-64 CPU complex.
//
// STATUS: interfaces + register model only. Instruction decoding, the dynamic
// recompiler (JIT) and the thread scheduler are future milestones (see
// docs/ROADMAP.md). Nothing here executes guest code yet — and that is the
// honest state of every PS5 emulator effort on earth.
#pragma once

#include "ps5emu/core/log.h"
#include "ps5emu/core/types.h"

#include <array>
#include <string_view>

namespace ps5emu::core::cpu {

// PS5 hardware reference: 8x Zen 2 cores, x86-64 ISA.
inline constexpr u32 kHardwareCoreCount = 8;

struct CpuConfig {
    VAddr entry_point = 0;
    u32 core_count = kHardwareCoreCount;
};

// Architectural state of one emulated core (x86-64 subset relevant for
// fetch/decode; the full machine state — XMM/YMM, MSRs, etc. — lands with the
// decoder milestone).
struct CoreState {
    std::array<u64, 16> gpr{}; // RAX..R15
    u64 rip = 0;               // instruction pointer
    u32 rflags = 0;            // reduced flags word
    u64 instructions_retired = 0;
    bool halted = false;
};

// Contract every CPU implementation (interpreter today, JIT tomorrow) fulfills.
class ICpu {
public:
    virtual ~ICpu() = default;

    [[nodiscard]] virtual std::string_view name() const = 0;
    virtual bool initialize(const CpuConfig &config) = 0;

    // Retires guest instructions until `state.halted` or `max_instructions`
    // have executed; returns the number retired.
    virtual u64 step(CoreState &state, u64 max_instructions) = 0;

    virtual void request_halt(CoreState &state) = 0;
};

// --- x86-64 decode scaffolding ---------------------------------------------

enum class OpcodeClass : u8 {
    Unknown,
    Nop,
    Halt,
    Ret,
};

struct DecodeResult {
    bool ok = false;
    u8 length = 0; // instruction length in bytes (0 when !ok)
    OpcodeClass class_ = OpcodeClass::Unknown;
    u8 opcode = 0;
};

// Minimal decoder that recognizes a few single-byte opcodes. It exists to
// prove out the fetch/decode plumbing and give tests something concrete; the
// full Zen 2 decode tables, prefixes and ModRM/SIB/displacement handling are a
// major roadmap milestone (docs/ROADMAP.md, M2).
class X86Decoder {
public:
    [[nodiscard]] DecodeResult decode(const u8 *code, Size available) const {
        DecodeResult result{};
        if (code == nullptr || available == 0) {
            return result;
        }
        result.opcode = code[0];
        switch (code[0]) {
        case 0x90: // NOP
            result = {true, 1, OpcodeClass::Nop, 0x90};
            break;
        case 0xF4: // HLT
            result = {true, 1, OpcodeClass::Halt, 0xF4};
            break;
        case 0xC3: // RET
            result = {true, 1, OpcodeClass::Ret, 0xC3};
            break;
        default:
            break; // TODO(roadmap): full opcode map.
        }
        return result;
    }
};

} // namespace ps5emu::core::cpu