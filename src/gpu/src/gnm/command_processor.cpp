// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/gpu/gnm/command_processor.h"

#include <cstring>

namespace ps5emu::gpu {

namespace {
constexpr u32 kSlotBytes = 16;
constexpr u32 kRequiredRequestCount = 3; // dwords after the header
} // namespace

std::vector<Packet> CommandProcessor::parse(const u8 *data, u32 size) {
    std::vector<Packet> packets;
    if (data == nullptr) {
        return packets;
    }

    for (u32 offset = 0; offset + kSlotBytes <= size; offset += kSlotBytes) {
        u32 header = 0;
        u32 payload[3] = {0, 0, 0};
        std::memcpy(&header, data + offset, sizeof(header));
        std::memcpy(payload, data + offset + 4, sizeof(payload));

        const u32 type = header >> 29; // bits 31:29
        const u32 count = header & 0x1FFF'FFFF;

        // Malformed slot: halt parsing here (see header comment). Unassigned
        // type 7, the rejected IndirectBuffer type, wrong request counts,
        // and non-zero payload2 all fail the same check.
        if (type > static_cast<u32>(PacketType::UserMarker) ||
            type == static_cast<u32>(PacketType::IndirectBuffer) ||
            count != kRequiredRequestCount || payload[2] != 0) {
            break;
        }

        Packet packet;
        packet.type = static_cast<PacketType>(type);
        packet.request_count = count;
        packet.payload0 = payload[0];
        packet.payload1 = payload[1];
        packets.push_back(packet);
    }

    return packets;
}

u32 CommandProcessor::encode(u8 *out, PacketType type, u32 request_count, u32 payload0,
                             u32 payload1) {
    const u32 dwords[4] = {(static_cast<u32>(type) << 29) | (request_count & 0x1FFF'FFFF), payload0,
                           payload1, 0};
    std::memcpy(out, dwords, kSlotBytes);
    return kSlotBytes;
}

void CommandProcessor::execute(const std::vector<Packet> &packets, ICommandSink &sink) {
    for (const Packet &packet : packets) {
        ++stats_.packets;
        switch (packet.type) {
        case PacketType::Noop:
            break;
        case PacketType::Draw:
            ++stats_.draws;
            sink.on_draw(packet.payload0);
            break;
        case PacketType::SetContextRegister:
        case PacketType::SetShaderRegister:
            registers_[packet.payload0] = packet.payload1;
            ++stats_.register_writes;
            break;
        case PacketType::EventWrite:
            ++stats_.events;
            sink.on_event_write(packet.payload0);
            break;
        case PacketType::DataMove:
            ++stats_.data_moves;
            sink.on_data_move(packet.payload0, packet.payload1);
            break;
        case PacketType::UserMarker:
            // Debug marker: a real processor could emit a trace event here.
            break;
        case PacketType::IndirectBuffer:
            // parse() rejects these; defensive counting only.
            ++stats_.errors;
            break;
        }
    }
}

u32 CommandProcessor::read_register(u32 offset) const {
    const auto it = registers_.find(offset);
    return it == registers_.end() ? 0 : it->second;
}

} // namespace ps5emu::gpu