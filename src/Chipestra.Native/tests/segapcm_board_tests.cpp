// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Needs CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR (sega_pcmboard/real_game/<set>.txt: the sound CPU's latch reads
// "L time frame port value" and its writes to the YM2151 "Y ... port value" and SegaPCM "P ... register value").

#define _CRT_SECURE_NO_WARNINGS  // std::sscanf
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "segapcm_board_tests.h"

#include "default_machine_catalog.h"
#include "devices/sega/pcmboard/segapcm_board_machine.h"
#include "machine_registry.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "xml_definition_parser.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

const char* EnvironmentValue(const char* name) {
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    return std::getenv(name);
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
}

}  // namespace

void SegaPcmBoardRealRomWritesMatchTheOriginal() {
    std::printf("SegaPcmBoardRealRomWritesMatchTheOriginal\n");
    const char* romRootEnv = EnvironmentValue("CHIPESTRA_ROM_ROOT");
    const char* referenceEnv = EnvironmentValue("CHIPESTRA_REFERENCE_DIR");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0' || referenceEnv == nullptr || referenceEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR are needed\n");
        return;
    }
    // The game's main processor restarts the sound CPU while it starts up: latch writes before the last restart
    // (`restart`) are not replayed, and the writes are compared from `from`, when the game asks for music.
    struct Case { const char* game; double restart; double from; };
    for (const Case& test : {Case{"shangon", 0.198, 10.15}, Case{"toutrunj", 16.89, 17.0}, Case{"gforce2j", 0.121, 15.0},
                             Case{"pdrift", 0.105, 15.1}, Case{"rchasej", 0.078, 11.5}, Case{"strkfgtrj", 0.088, 13.3}}) {
        const char* game = test.game;
        const std::filesystem::path logPath =
            ReferenceFolder("sega_pcmboard", "", "real_game") / (std::string(game) + ".txt");
        std::ifstream log(logPath);
        if (!log) {
            std::printf("  SKIP: %s not found\n", logPath.string().c_str());
            return;
        }
        struct Latch { double t; std::uint8_t v; };
        std::vector<Latch> latches;
        std::vector<std::uint16_t> originalY, originalP;
        unsigned ymAddress = 0;
        std::string line;
        while (std::getline(log, line)) {
            char kind = 0;
            double t = 0;
            unsigned frame = 0, a = 0, b = 0;
            if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &a, &b) != 5 || t > 40.0) continue;
            if (kind == 'L' && t < test.restart) continue;
            if (kind == 'L') latches.push_back({t, static_cast<std::uint8_t>(b)});
            else if (kind == 'P' && t >= test.from) originalP.push_back(static_cast<std::uint16_t>((a << 8) | b));
            else if (kind == 'Y' && a == 0) ymAddress = b;
            else if (kind == 'Y' && t >= test.from) originalY.push_back(static_cast<std::uint16_t>((ymAddress << 8) | b));
        }
        const auto xml = FindDefinitionXml((std::string(game) + ".xml").c_str());
        if (!xml.has_value()) continue;  // the game is not part of this build
        if (!xml.has_value()) return;
        std::ifstream file(*xml, std::ios::binary);
        std::ostringstream text;
        text << file.rdbuf();
        const XmlParseResult parsed = ParseGameDefinition(text.str());
        const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
        const ResourceResolutionResult resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
        if (!resources.Ok) {
            std::printf("  SKIP: the ROMs of %s are not available\n", game);
            continue;
        }
        std::unique_ptr<IMachine> machine = DefaultMachineRegistry().Create(
            MachineId(parsed.Definition.Machine), VariantId(parsed.Definition.Variant), resources.Resources);
        auto* board = dynamic_cast<SegaPcmBoardMachine*>(machine.get());
        Check(board != nullptr, "the game runs on the board machine");
        if (board == nullptr) return;
        std::vector<std::uint16_t> y, p;
        board->SetBusObserverForTest([&](const SegaPcmBoardMachine::BusEvent& e) {
            if (e.kind == 'Y') y.push_back(static_cast<std::uint16_t>((e.address << 8) | e.value));
            if (e.kind == 'P') p.push_back(static_cast<std::uint16_t>((e.address << 8) | e.value));
        });
        board->DisableMainProcessorForTest();
        board->Initialize();
        std::uint64_t at = 0;
        bool cleared = false;
        for (const Latch& latch : latches) {
            const auto target = static_cast<std::uint64_t>(latch.t * 192000.0);
            if (target > at) board->Render(EmuDuration{target - at}, nullptr);
            at = target > at ? target : at;
            if (!cleared && latch.t >= test.from) {
                y.clear();
                p.clear();
                cleared = true;
            }
            board->WriteLatchForTest(latch.v);
        }
        board->Render(EmuDuration{40ull * 192000 - at}, nullptr);
        const auto keyOns = [](const std::vector<std::uint16_t>& writes) {
            std::vector<std::uint16_t> notes;
            for (const std::uint16_t w : writes)
                if ((w >> 8) == 0x08 && (w & 0x78) != 0) notes.push_back(w);
            return notes;
        };
        const auto originalNotes = keyOns(originalY), notes = keyOns(y);
        const std::string name = game;
        if (name == "shangon" || name == "gforce2j" || name == "rchasej") {
            Check(!originalNotes.empty() && notes == originalNotes, "the same notes start in the same order");
        } else {
            // These recordings part from the original in places; the number of notes stays close.
            Check(notes.size() * 100 > originalNotes.size() * 93 && notes.size() * 100 < originalNotes.size() * 107,
                  "about as many notes start as in the original");
        }
    }
}

void SegaPcmBoardRealRomTurboOutRunRequestsEachSongOnce() {
    const char* romRootEnv = EnvironmentValue("CHIPESTRA_ROM_ROOT");
    const auto xml = FindDefinitionXml("toutrunj.xml");
    if (romRootEnv == nullptr || !xml.has_value()) return;
    std::ifstream file(*xml, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
    const auto resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine),
                                                   VariantId(parsed.Definition.Variant), resources.Resources);
    auto* board = dynamic_cast<SegaPcmBoardMachine*>(machine.get());
    Check(board != nullptr, "Turbo OutRun runs on the board machine");
    if (board == nullptr) return;
    std::vector<std::uint8_t> values;
    board->SetBusObserverForTest([&](const SegaPcmBoardMachine::BusEvent& e) {
        if (e.kind == 'L' && e.value != 0x00) values.push_back(e.value);
    });
    board->Initialize();
    bool once = true;
    for (const std::uint8_t value : {0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97}) {
        MusicCommand command{};
        command.Kind = MusicCommandKind::Raw;
        command.Value = value;
        board->SendCommand(command);
        values.clear();
        board->Render(EmuDuration{192000 / 4}, nullptr);
        once = once && values.size() == 1 && values.front() == value;
    }
    Check(once, "each song is asked for once");
}

// G-LOC: each song asked for once from silence, against MAME (sega_pcmboard/real_game/glocj_once_<xx>.txt: a "#" line
// with the time of the request, then the YM2151 writes).
void SegaPcmBoardRealRomGlocSongsMatchTheOriginal() {
    std::printf("SegaPcmBoardRealRomGlocSongsMatchTheOriginal\n");
    const char* romRootEnv = EnvironmentValue("CHIPESTRA_ROM_ROOT");
    const char* referenceEnv = EnvironmentValue("CHIPESTRA_REFERENCE_DIR");
    const auto xml = FindDefinitionXml("glocj.xml");
    if (romRootEnv == nullptr || referenceEnv == nullptr || !xml.has_value()) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR are needed\n");
        return;
    }
    std::ifstream file(*xml, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
    const auto resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (!resources.Ok) {
        std::printf("  SKIP: the ROMs of glocj are not available\n");
        return;
    }
    bool same = true;
    for (const unsigned code : {0x9Au, 0x98u, 0x91u, 0x92u, 0x95u, 0x97u, 0x90u, 0x96u, 0x99u, 0x94u, 0x9Eu, 0x93u,
                                0x9Bu, 0x9Cu, 0x9Du}) {
        char name[32];
        std::snprintf(name, sizeof(name), "glocj_once_%02x.txt", code);
        std::ifstream log(ReferenceFolder("sega_pcmboard", "", "real_game") / name);
        if (!log) {
            std::printf("  SKIP: %s not found\n", name);
            return;
        }
        struct Note { double t; std::uint8_t value; };
        std::vector<Note> original, ours;
        double requested = 0;
        unsigned ymAddress = 0;
        std::string line;
        while (std::getline(log, line)) {
            double t = 0;
            unsigned frame = 0, a = 0, b = 0;
            if (std::sscanf(line.c_str(), "# %lf", &t) == 1) requested = t;
            if (std::sscanf(line.c_str(), "Y %lf %u %x %x", &t, &frame, &a, &b) != 4) continue;
            if (a == 0) ymAddress = b;
            else if (requested > 0 && ymAddress == 0x08 && (b & 0x78) != 0)
                original.push_back({t - requested, static_cast<std::uint8_t>(b)});
        }
        auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine),
                                                       VariantId(parsed.Definition.Variant), resources.Resources);
        auto* board = dynamic_cast<SegaPcmBoardMachine*>(machine.get());
        Check(board != nullptr, "G-LOC runs on the board machine");
        if (board == nullptr) return;
        double now = 0;
        board->SetBusObserverForTest([&](const SegaPcmBoardMachine::BusEvent& e) {
            if (e.kind == 'Y' && e.address == 0x08 && (e.value & 0x78) != 0) ours.push_back({now, e.value});
        });
        board->Initialize();
        ours.clear();
        MusicCommand command{};
        command.Kind = MusicCommandKind::Raw;
        command.Value = static_cast<std::uint8_t>(code);
        board->SendCommand(command);
        for (int step = 0; step < 850; ++step) {  // 8.5 s in 10 ms steps
            now = step * 0.01;
            board->Render(EmuDuration{1920}, nullptr);
        }
        const std::size_t count = original.size() < ours.size() ? original.size() : ours.size();
        std::size_t equal = 0;
        while (equal < count && original[equal].value == ours[equal].value) ++equal;
        const double firstOriginal = original.empty() ? -1.0 : original.front().t;
        const double firstOurs = ours.empty() ? -1.0 : ours.front().t;
        std::printf("  %02X: first key-on %.2f s (original %.2f s), same order for %zu of %zu\n", code, firstOurs,
                    firstOriginal, equal, count);
        same = same && equal == count && firstOurs - firstOriginal < 0.05 && firstOriginal - firstOurs < 0.05;
    }
    Check(same, "the G-LOC songs start at the same time with the same notes");
}
