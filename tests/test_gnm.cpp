// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for the PM4-style command processor (AGC/GNM packet family) — the
// guest-command ingestion seam described in docs/RESEARCH.md sections 4-5.
#include "test_framework.h"

#include "ps5emu/gpu/gnm/command_processor.h"

#include <utility>
#include <vector>

using namespace ps5emu::gpu;

namespace {

// Records everything the processor dispatches, so execution can be asserted
// without a GPU backend attached.
class RecordingSink final : public ICommandSink {
public:
    void on_draw(u32 count) override { draws.push_back(count); }
    void on_event_write(u32 event) override { events.push_back(event); }
    void on_data_move(u32 destination, u32 size) override {
        transfers.push_back({destination, size});
    }

    std::vector<u32> draws;
    std::vector<u32> events;
    std::vector<std::pair<u32, u32>> transfers;
};

} // namespace

TEST(CommandProcessor, EncodeParseRoundtrip) {
    u8 buffer[16];
    const u32 written = CommandProcessor::encode(buffer, PacketType::Draw, 3, 77, 0xABCD);
    CHECK_EQ(written, 16u);

    const auto packets = CommandProcessor::parse(buffer, written);
    REQUIRE_EQ(packets.size(), std::size_t{1});
    CHECK_TRUE(packets[0].type == PacketType::Draw);
    CHECK_EQ(packets[0].request_count, 3u);
    CHECK_EQ(packets[0].payload0, 77u);
    CHECK_EQ(packets[0].payload1, 0xABCDu);
}

TEST(CommandProcessor, ExecuteDispatchesEveryPacketClassToSink) {
    u8 buffer[128]; // seven 16-byte slots
    u32 offset = 0;
    offset += CommandProcessor::encode(buffer + offset, PacketType::SetContextRegister, 3, 0x1234,
                                       0xDEAD);
    offset +=
        CommandProcessor::encode(buffer + offset, PacketType::SetShaderRegister, 3, 0x2000, 0xBEEF);
    offset += CommandProcessor::encode(buffer + offset, PacketType::Draw, 3, 3, 0);
    offset += CommandProcessor::encode(buffer + offset, PacketType::EventWrite, 3, 1, 0);
    offset +=
        CommandProcessor::encode(buffer + offset, PacketType::DataMove, 3, 0x8000'0000, 0x100);
    offset += CommandProcessor::encode(buffer + offset, PacketType::Noop, 3, 0, 0);
    offset += CommandProcessor::encode(buffer + offset, PacketType::UserMarker, 3, 7, 0);

    const auto packets = CommandProcessor::parse(buffer, offset);
    REQUIRE_EQ(packets.size(), std::size_t{7});

    RecordingSink sink;
    CommandProcessor processor;
    processor.execute(packets, sink);

    CHECK_EQ(sink.draws.size(), std::size_t{1});
    CHECK_EQ(sink.draws[0], 3u);
    CHECK_EQ(sink.events.size(), std::size_t{1});
    CHECK_EQ(sink.events[0], 1u);
    REQUIRE_EQ(sink.transfers.size(), std::size_t{1});
    CHECK_EQ(sink.transfers[0].first, 0x8000'0000u);
    CHECK_EQ(sink.transfers[0].second, 0x100u);

    // Both register-write families land in the processor's register file.
    CHECK_EQ(processor.read_register(0x1234), 0xDEADu);
    CHECK_EQ(processor.read_register(0x2000), 0xBEEFu);
    CHECK_EQ(processor.read_register(0x9999), 0u); // untouched reads as zero

    CHECK_EQ(processor.stats().packets, 7ull);
    CHECK_EQ(processor.stats().draws, 1ull);
    CHECK_EQ(processor.stats().register_writes, 2ull);
    CHECK_EQ(processor.stats().events, 1ull);
    CHECK_EQ(processor.stats().data_moves, 1ull);
    CHECK_EQ(processor.stats().errors, 0ull);
}

TEST(CommandProcessor, MalformedStreamsHaltParsing) {
    u8 buffer[48];
    u32 offset = CommandProcessor::encode(buffer, PacketType::Noop, 3, 0, 0);
    // DISPATCH_INDIRECT is a known type the subset rejects at parse time.
    offset += CommandProcessor::encode(buffer + offset, PacketType::IndirectBuffer, 3, 1, 0);

    const auto packets = CommandProcessor::parse(buffer, 32);
    CHECK_EQ(packets.size(), std::size_t{1}); // only the clean slot before the rejection

    // A trailing partial slot is ignored entirely.
    const auto truncated = CommandProcessor::parse(buffer, 5);
    CHECK_TRUE(truncated.empty());

    // Wrong request count halts parsing as well.
    u8 bad[16];
    CommandProcessor::encode(bad, PacketType::Draw, 2, 0, 0);
    const auto wrong_count = CommandProcessor::parse(bad, 16);
    CHECK_TRUE(wrong_count.empty());

    // Non-zero payload2 (reserved) halts parsing as well.
    u8 dirty[16];
    CommandProcessor::encode(dirty, PacketType::Draw, 3, 0, 0);
    dirty[12] = 0x01;
    const auto dirty_result = CommandProcessor::parse(dirty, 16);
    CHECK_TRUE(dirty_result.empty());

    // Null input is safe.
    const auto none = CommandProcessor::parse(nullptr, 16);
    CHECK_TRUE(none.empty());
}

TEST(CommandProcessor, ResetClearsStatsAndRegisters) {
    u8 buffer[16];
    CommandProcessor::encode(buffer, PacketType::SetContextRegister, 3, 0x10, 0x20);
    const auto packets = CommandProcessor::parse(buffer, 16);

    RecordingSink sink;
    CommandProcessor processor;
    processor.execute(packets, sink);
    CHECK_EQ(processor.read_register(0x10), 0x20u);

    processor.reset();
    CHECK_EQ(processor.read_register(0x10), 0u);
    CHECK_EQ(processor.stats().register_writes, 0ull);
    CHECK_EQ(processor.stats().packets, 0ull);
}