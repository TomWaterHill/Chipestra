// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Shared PASS/FAIL check helper for the native test executable
// (tests/native_lifecycle_tests.cpp and tests/resource_resolver_tests.cpp),
// shared by all test source files. Plain
// assert-style checks, not a general test framework - see
// native_lifecycle_tests.cpp's top-of-file comment for why.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

inline int g_failures = 0;
inline int g_passes = 0;

inline void Check(bool condition, const char* description) {
    if (condition) {
        ++g_passes;
        std::printf("  PASS: %s\n", description);
    } else {
        std::printf("  FAIL: %s\n", description);
        ++g_failures;
    }
}

// Sharded runs: with CHIPESTRA_TEST_SHARD=<k>/<n> (k = 0..n-1) the process runs only the tests that the
// deterministic assignment below gives to shard k, so n processes together run every test exactly once.
// Without the variable every test runs. Tests are assigned in the order they are reached, each to the
// shard with the smallest total cost so far (cost in seconds from a measured run; unlisted tests count 1),
// so every process computes the same assignment.
struct TestShardCost {
    const char* name;
    int seconds;
};

inline bool ShouldRunTest(const char* name) {
    static const TestShardCost kCosts[] = {
        {"AkumajouViaDefinitionXmlRealRomMatchesTheRealGame", 49},
        {"MegaDriveTimeTraxMatchesTheOriginalsChipWrites", 49},
        {"EveryMachineKeepsPlayingThroughTheCAbiAfterSwitchesAndReset", 36},
        {"ManyGameSwitchesOverTheEndpointKeepTheOverflowAndTheResourcesFlat", 14},
        {"LagrangeViaDefinitionXmlRealRomMatchesTheRealGame", 34},
        {"AkumajouDmcReadsDependOnTheBankOnlyForTheVoices", 31},
        {"GimmickViaDefinitionXmlRealRomMatchesTheRealGame", 26},
        {"MegaDrive68kStarCruiserReplayMatchesTheOriginalsChipWrites", 17},
        {"Smb3ViaDefinitionXmlRealRomMatchesTheRealGame", 15},
        {"NesMachineViaDefinitionXmlRealRomPlaysAllSongs", 14},
        {"FdsMachineViaDefinitionXmlRealDisk", 12},
        {"MegaDriveSorcerianMatchesTheOriginalsChipWrites", 11},
        {"MegaDrive68kBattleMania2ReplayMatchesTheOriginalsChipWrites", 9},
        {"DragonSpiritWsgRealRomPlaysEveryListedNumber", 9},
        {"RollingThunderViaDefinitionXmlRealRomMatchesTheRealGame", 8},
        {"MegaDrive68kSuper32xGamesPlayFromTheMegaDriveSide", 8},
        {"BubbleSystemBiosViaDefinitionXmlRealRomBringUp", 7},
        {"Model1ViaDefinitionXmlRealRomMatchesTheOriginal", 7},
        {"Sega32xMusicMachineMatchesTheGamesSongWrites", 6},
        {"MegaDrive68kPhantasyStar4ReplayMatchesTheOriginalsChipWrites", 6},
        {"MegaDrive68kGauntlet4ReplayMatchesTheOriginalsChipWrites", 6},
        {"SilverSurferViaDefinitionXmlRealRomMatchesTheRealGame", 6},
        {"GyrussChannelMeterAbiDuringRealPlaybackReportsPerChannelPeak", 5},
        {"SpaceHarrierSongSwitchThroughTheCAbiKeepsPlaying", 5},
        {"SfSongSwitchThroughTheCAbiKeepsPlaying", 5},
        {"Model3DigitalSoundBoardsStartTheirMusicSoonAfterTheRequest", 5},
    };
    static int shard = -1;
    static int shardCount = 0;
    static bool parsed = false;
    static std::vector<int> load;
    if (!parsed) {
        parsed = true;
        char* spec = nullptr;
        std::size_t specSize = 0;
        _dupenv_s(&spec, &specSize, "CHIPESTRA_TEST_SHARD");
        int k = 0;
        int n = 0;
        if (spec != nullptr) {
            char* end = nullptr;
            k = static_cast<int>(std::strtol(spec, &end, 10));
            if (end != spec && *end == '/') n = static_cast<int>(std::strtol(end + 1, nullptr, 10));
            std::free(spec);
        }
        if (n > 0 && k >= 0 && k < n) {
            shard = k;
            shardCount = n;
            load.assign(static_cast<std::size_t>(n), 0);
        }
    }
    bool run = true;
    if (shardCount > 0) {
        int cost = 1;
        for (const TestShardCost& c : kCosts) {
            if (std::strcmp(c.name, name) == 0) {
                cost = c.seconds;
                break;
            }
        }
        int best = 0;
        for (int i = 1; i < shardCount; ++i) {
            if (load[static_cast<std::size_t>(i)] < load[static_cast<std::size_t>(best)]) {
                best = i;
            }
        }
        load[static_cast<std::size_t>(best)] += cost;
        run = (best == shard);
    }
    if (run) {
        std::printf("== TEST %s\n", name);
    }
    return run;
}

#define RUN_TEST(fn) \
    do { \
        if (ShouldRunTest(#fn)) { \
            fn(); \
        } \
    } while (0)
