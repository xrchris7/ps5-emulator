// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"

#include "ps5emu/core/hle/hle.h"
#include "ps5emu/core/hle/sce_modules.h"

#include <memory>

using namespace ps5emu::core;

TEST(SceModules, DefaultRegistryContainsCoreSystemModules) {
    auto registry = hle::make_default_hle_registry();
    REQUIRE_TRUE(registry != nullptr);
    CHECK_EQ(registry->count(), Size{8});
    CHECK_TRUE(registry->find("libkernel") != nullptr);
    CHECK_TRUE(registry->find("libSceLibcInternal.sprx") != nullptr);
    CHECK_TRUE(registry->find("libSceGnmDriver.sprx") != nullptr);
    CHECK_TRUE(registry->find("libScePad") != nullptr);
    CHECK_TRUE(registry->find("libSceAudioOut") != nullptr);
    CHECK_TRUE(registry->find("libSceRtcLib") != nullptr);
    CHECK_TRUE(registry->find("libSceDisplay") != nullptr);
    CHECK_TRUE(registry->find("libSceSysmem") != nullptr);
    CHECK_TRUE(registry->find("libSceNonexistent") == nullptr);
}

TEST(SceModules, SymbolResolutionWithinModule) {
    auto registry = hle::make_default_hle_registry();
    REQUIRE_TRUE(registry != nullptr);

    auto *gnm = static_cast<hle::SceModule *>(registry->find("libSceGnmDriver.sprx"));
    REQUIRE_TRUE(gnm != nullptr);
    CHECK_TRUE(gnm->find("sceGnmSubmitCommandBuffers") != nullptr);
    CHECK_TRUE(gnm->find("sceGnmSetupRenderPass") != nullptr);
    CHECK_TRUE(gnm->find("notARealSymbol") == nullptr);
    CHECK_TRUE(gnm->functions().size() >= 3);
    CHECK_TRUE(std::string(gnm->name()) == "libSceGnmDriver.sprx");
}

TEST(SceModules, StubImplementationsReturnDocumentedValues) {
    auto registry = hle::make_default_hle_registry();
    REQUIRE_TRUE(registry != nullptr);

    const u64 args[6] = {0, 0, 0, 0, 0, 0};

    auto *pad = static_cast<hle::SceModule *>(registry->find("libScePad"));
    REQUIRE_TRUE(pad != nullptr);
    const hle::SceFunction *read_state = pad->find("scePadReadState");
    REQUIRE_TRUE(read_state != nullptr);
    CHECK_EQ(read_state->impl(args, 6), 0ull); // diagnostic stub

    auto *rtc = static_cast<hle::SceModule *>(registry->find("libSceRtcLib"));
    REQUIRE_TRUE(rtc != nullptr);
    const hle::SceFunction *resolution = rtc->find("sceRtcGetTickResolution");
    REQUIRE_TRUE(resolution != nullptr);
    CHECK_EQ(resolution->impl(args, 1), 1000000000ull); // documented placeholder
}

TEST(SceModules, DuplicateRegistrationIsRejected) {
    hle::HleRegistry registry;
    CHECK_EQ(hle::register_default_sce_modules(registry), Size{8});
    // Every name collides on the second pass: nothing is registered twice.
    CHECK_EQ(hle::register_default_sce_modules(registry), Size{0});
    CHECK_EQ(registry.count(), Size{8});
}

TEST(SceModules, NidStyleHashingResolvesSymbols) {
    // Deterministic and distinct across the registered symbol set.
    CHECK_EQ(hle::nid_of_symbol("scePadReadState"), hle::nid_of_symbol("scePadReadState"));
    CHECK_TRUE(hle::nid_of_symbol("scePadReadState") != hle::nid_of_symbol("scePadOpen"));

    auto registry = hle::make_default_hle_registry();
    REQUIRE_TRUE(registry != nullptr);
    auto *pad = static_cast<hle::SceModule *>(registry->find("libScePad"));
    REQUIRE_TRUE(pad != nullptr);

    const hle::SceFunction *by_name = pad->find("scePadReadState");
    REQUIRE_TRUE(by_name != nullptr);
    CHECK_TRUE(by_name->nid != 0);

    const hle::SceFunction *by_nid = pad->find_by_nid(by_name->nid);
    REQUIRE_TRUE(by_nid != nullptr);
    CHECK_EQ(by_nid->nid, by_name->nid);
    CHECK_TRUE(pad->find_by_nid(0xDEADBEEF) == nullptr);
}

TEST(SceModules, RegistryLifecycleRunsModuleInitializeAndShutdown) {
    auto registry = hle::make_default_hle_registry();
    REQUIRE_TRUE(registry != nullptr);
    CHECK_TRUE(registry->initialize_all());
    // names() is populated after initialization; shutdown must be safe twice.
    registry->shutdown_all();
    registry->shutdown_all();
    CHECK_TRUE(registry->find("libkernel") != nullptr);
}