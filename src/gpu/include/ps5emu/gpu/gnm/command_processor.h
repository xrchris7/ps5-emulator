// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// PM4-style command processor (GNM/AGC family).
//
// Design source: both the PS4 (GNM/GNMX) and PS5 (AGC) GPUs consume command
// streams built from AMD PM4 packets. Public reverse-engineering work —
// shadPS4's Liverpool command processor and the BC-250 native-GPU project —
// shows PS5 AGC command buffers are standard PM4 type-3 packets: register
// writes (SET_CONTEXT_REG / SET_SH_REG), draws and index fetches, data moves
// (WRITE_DATA / COPY_DATA / DMA_DATA), and releases/events for
// synchronization. See docs/RESEARCH.md sections 4-5.
//
// This module implements an honest, testable SUBSET of that structure — a
// fixed 16-byte slot stream with a PM4-like header — so the rest of the
// stack (null + Vulkan backends, tests, the future libSceGnmDriver HLE
// entry points) has the real command-ingestion seam to build on. It does
// NOT claim full AGC/GNM fidelity; extending toward it is roadmap M3.
//
// Slot layout (little-endian host assumed; 16 bytes per slot):
//   dword 0  header:  bits 31:29 = packet type (see PacketType).
//                     Note: real PM4 packs the type into bits 30:29, uses
//                     bit 31 as an "indirect" flag, and carries per-packet
//                     opcodes inside the payload. This subset widens the
//                     type field to three bits for clarity and does not
//                     support indirect buffers.
//                     bits 28:0  = request count (dwords after the header;
//                                   must be exactly 3 for this subset)
//   dword 1  payload0 — type-dependent (draw count / register offset /
//                       event id / DMA destination)
//   dword 2  payload1 — type-dependent (register value / DMA size)
//   dword 3  payload2 — reserved, must be 0 in this subset
#pragma once

#include "ps5emu/core/types.h"

#include <unordered_map>
#include <vector>

namespace ps5emu::gpu {

// Core value types (ps5emu/core/types.h), same convention as the rest of
// the gpu module.
using core::u32;
using core::u64;
using core::u8;

// Packet types named after the AGC/GNM PM4 family (docs/RESEARCH.md §5):
// SET_CONTEXT_REG, SET_SH_REG, RELEASE_MEM, WRITE_DATA/COPY_DATA/DMA_DATA,
// DISPATCH_INDIRECT, DRAW. This subset folds the three data-move packets
// into one type; full per-packet payload layouts are roadmap M3 work.
enum class PacketType : u32 {
    Noop = 0,
    EventWrite = 1,         // RELEASE_MEM-style: signal a synchronization event
    IndirectBuffer = 2,     // DISPATCH_INDIRECT: rejected at parse time (M3+)
    Draw = 3,               // DRAW: payload0 = draw/index count
    SetContextRegister = 4, // SET_CONTEXT_REG: payload0 = offset, payload1 = value
    SetShaderRegister = 5,  // SET_SH_REG: payload0 = offset, payload1 = value
    DataMove = 6,           // WRITE_DATA/COPY_DATA/DMA_DATA: payload0 = destination,
                            // payload1 = size
    UserMarker = 7,         // debug marker (ps5-emulator extension)
};

struct Packet {
    PacketType type = PacketType::Noop;
    u32 request_count = 0;
    u32 payload0 = 0;
    u32 payload1 = 0;
};

// Receives executed packets. The null backend logs and counts; the Vulkan
// backend will map Draw -> vkCmdDraw, DmaData -> buffer upload, and so on.
class ICommandSink {
public:
    virtual ~ICommandSink() = default;

    virtual void on_draw(u32 count) = 0;
    virtual void on_event_write(u32 event) = 0;
    virtual void on_data_move(u32 destination, u32 size) = 0;
};

class CommandProcessor {
public:
    struct Stats {
        u64 packets = 0;
        u64 draws = 0;
        u64 register_writes = 0;
        u64 events = 0;
        u64 data_moves = 0;
        u64 errors = 0;
    };

    // Parses a stream of 16-byte slots. Halts at the first malformed slot
    // (trailing partial slot, unassigned type, wrong request count,
    // non-zero payload2) — a real command processor would stall or reset
    // the GPU there; we return what parsed cleanly and let stats show why.
    [[nodiscard]] static std::vector<Packet> parse(const u8 *data, u32 size);

    // Encodes one slot into `out` (16 bytes); returns 16. Helper for tests
    // and fixture builders.
    static u32 encode(u8 *out, PacketType type, u32 request_count, u32 payload0, u32 payload1);

    // Executes parsed packets against `sink`. SetRegister packets accumulate
    // in an internal register file readable via read_register().
    void execute(const std::vector<Packet> &packets, ICommandSink &sink);

    [[nodiscard]] u32 read_register(u32 offset) const;
    [[nodiscard]] const Stats &stats() const { return stats_; }

    void reset() {
        stats_ = Stats{};
        registers_.clear();
    }

private:
    std::unordered_map<u32, u32> registers_;
    Stats stats_{};
};

} // namespace ps5emu::gpu