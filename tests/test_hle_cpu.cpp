// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/cpu/cpu.h"
#include "ps5emu/core/hle/hle.h"

using namespace ps5emu::core;

// --- HLE registry -----------------------------------------------------------

namespace {
class TestLibrary final : public hle::IHleLibrary {
public:
    explicit TestLibrary(std::string name) : name_(std::move(name)) {}
    [[nodiscard]] std::string_view name() const override { return name_; }
    [[nodiscard]] std::string_view version() const override { return "1.2.3"; }

private:
    std::string name_;
};
} // namespace

TEST(Hle, RegisterAndFind) {
    hle::HleRegistry registry;
    CHECK_TRUE(registry.register_library(std::make_unique<hle::NullHleLibrary>()));
    CHECK_TRUE(registry.find("null") != nullptr);
    CHECK_TRUE(registry.find("missing") == nullptr);

    // Duplicate names are rejected.
    CHECK_FALSE(registry.register_library(std::make_unique<hle::NullHleLibrary>()));
    CHECK_EQ(registry.count(), static_cast<Size>(1));

    // Null registration is rejected.
    CHECK_FALSE(registry.register_library(nullptr));
}

TEST(Hle, NamesAndInitializeAll) {
    hle::HleRegistry registry;
    REQUIRE_TRUE(registry.register_library(std::make_unique<TestLibrary>("lib-a")));
    REQUIRE_TRUE(registry.register_library(std::make_unique<TestLibrary>("lib-b")));

    const auto names = registry.names();
    REQUIRE_EQ(names.size(), static_cast<size_t>(2));
    CHECK_EQ(names[0], "lib-a");
    CHECK_EQ(names[1], "lib-b");

    CHECK_TRUE(registry.initialize_all());
    registry.shutdown_all();
    CHECK_TRUE(registry.find("lib-b") != nullptr);
}

// --- x86-64 decode scaffolding ------------------------------------------------

TEST(Cpu, DecoderRecognizesKnownOpcodes) {
    cpu::X86Decoder decoder;

    const u8 nop_code = 0x90;
    auto result = decoder.decode(&nop_code, 1);
    CHECK_TRUE(result.ok);
    CHECK_EQ(static_cast<int>(result.length), 1);
    CHECK_TRUE(result.class_ == cpu::OpcodeClass::Nop);

    const u8 hlt_code = 0xF4;
    result = decoder.decode(&hlt_code, 1);
    CHECK_TRUE(result.ok);
    CHECK_TRUE(result.class_ == cpu::OpcodeClass::Halt);

    const u8 ret_code = 0xC3;
    result = decoder.decode(&ret_code, 1);
    CHECK_TRUE(result.ok);
    CHECK_TRUE(result.class_ == cpu::OpcodeClass::Ret);
}

TEST(Cpu, DecoderRejectsUnknownAndEmpty) {
    cpu::X86Decoder decoder;
    CHECK_FALSE(decoder.decode(nullptr, 4).ok);
    CHECK_FALSE(decoder.decode(reinterpret_cast<const u8 *>(""), 0).ok);

    const u8 unknown_code = 0x0F; // prefix of a two-byte opcode — unsupported so far
    CHECK_FALSE(decoder.decode(&unknown_code, 1).ok);
}

TEST(Cpu, HardwareReferenceConstants) {
    CHECK_EQ(cpu::kHardwareCoreCount, 8u);
    cpu::CoreState state{};
    CHECK_FALSE(state.halted);
    CHECK_EQ(state.gpr.size(), static_cast<size_t>(16));
}