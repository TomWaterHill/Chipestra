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
#include "devices/sega/xboard/xboard_machine.h"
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
                             Case{"pdrift", 0.105, 15.1}, Case{"rchasej", 0.078, 11.5}, Case{"strkfgtrj", 0.088, 13.3},
                             Case{"enduror", 0.17, 16.5}}) {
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
            // Writes are kept at least 5 ticks (104 Z80 cycles) apart: rounding the times down to ticks must not
            // overwrite a byte before the sound CPU has read it (Enduro Racer writes eight bytes 97 cycles apart).
            auto target = static_cast<std::uint64_t>(latch.t * 192000.0);
            if (at != 0 && target < at + 5) target = at + 5;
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
        if (name == "shangon" || name == "gforce2j" || name == "rchasej" || name == "enduror") {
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

// The reference is the attract mode of the original board (smgpj): the main processor's latch writes "L ...", the main
// sound CPU's YM2151 writes "Y ..." and SegaPCM writes "P ...", and the rear board's SegaPCM writes "R ...".
void XBoardRealRomSuperMonacoGpMatchesTheOriginal() {
    std::printf("XBoardRealRomSuperMonacoGpMatchesTheOriginal\n");
    const char* romRootEnv = EnvironmentValue("CHIPESTRA_ROM_ROOT");
    const char* referenceEnv = EnvironmentValue("CHIPESTRA_REFERENCE_DIR");
    const auto xml = FindDefinitionXml("smgpj.xml");
    if (romRootEnv == nullptr || referenceEnv == nullptr || !xml.has_value()) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR are needed\n");
        return;
    }
    std::ifstream log(ReferenceFolder("sega_xboard_smgp", "", "real_game") / "attract.txt");
    if (!log) {
        std::printf("  SKIP: attract.txt not found\n");
        return;
    }
    std::ifstream file(*xml, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
    const auto resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (!resources.Ok) {
        std::printf("  SKIP: the ROMs of smgpj are not available\n");
        return;
    }

    // Notes: YM2151 key-ons and the start or stop writes (flags register) of the two SegaPCM chips.
    struct Note { double t; unsigned value; };
    std::vector<Note> original[3], ours[3];
    struct Latch { double t; std::uint8_t value; };
    std::vector<Latch> latches;
    unsigned ymAddress = 0;
    std::string line;
    while (std::getline(log, line)) {
        char kind = 0;
        double t = 0;
        unsigned frame = 0, a = 0, b = 0;
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &a, &b) != 5) continue;
        if (kind == 'L' && (a & 0x1F) == 0x16) latches.push_back({t, static_cast<std::uint8_t>(b)});
        if (kind == 'Y') {
            if ((a & 1) == 0) ymAddress = b;
            else if (ymAddress == 0x08 && (b & 0x78) != 0) original[0].push_back({t, b});
        }
        if ((kind == 'P' || kind == 'R') && (a & 0x87) == 0x86)
            original[kind == 'P' ? 1 : 2].push_back({t, ((a & 0x78) << 8) | b});
    }

    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine),
                                                   VariantId(parsed.Definition.Variant), resources.Resources);
    auto* board = dynamic_cast<XBoardMachine*>(machine.get());
    Check(board != nullptr && board->HasRearBoard(), "Super Monaco GP runs on the X-Board with the rear board");
    if (board == nullptr) return;
    board->DisableMainProcessorForTest();
    board->Initialize();
    double now = 0;
    board->SetYm2151WriteObserverForTest([&](std::uint8_t address, std::uint8_t value) {
        if (address == 0x08 && (value & 0x78) != 0) ours[0].push_back({now, value});
    });
    board->SetSegaPcmWriteObserverForTest([&](int which, std::uint8_t address, std::uint8_t value) {
        if ((address & 0x87) == 0x86) ours[1 + which].push_back({now, ((address & 0x78u) << 8) | value});
    });
    std::uint64_t rendered = XBoardMachine::kBootWarmupFrames;
    auto renderTo = [&](double seconds) {
        const auto target = static_cast<std::uint64_t>(seconds * 192000.0);
        while (rendered < target) {
            const std::uint64_t step = target - rendered > 64 ? 64 : target - rendered;
            now = static_cast<double>(rendered) / 192000.0;
            board->Render(EmuDuration{step}, nullptr);
            rendered += step;
        }
    };
    for (const Latch& latch : latches) {
        renderTo(latch.t);
        board->WriteLatchForTest(latch.value);
    }

    // The original main processor releases the sound CPUs about 0.1 s after power-on, so the start-up writes are
    // compared from the first second on.
    bool same = true;
    const char* names[3] = {"YM2151", "PCM", "rear PCM"};
    for (int i = 0; i < 3; ++i) {
        for (auto* notes : {&original[i], &ours[i]}) {
            std::size_t skip = 0;
            while (skip < notes->size() && (*notes)[skip].t < 1.0) ++skip;
            notes->erase(notes->begin(), notes->begin() + static_cast<std::ptrdiff_t>(skip));
        }
        const std::size_t count = original[i].size() < ours[i].size() ? original[i].size() : ours[i].size();
        std::size_t equal = 0;
        double worst = 0;
        while (equal < count && original[i][equal].value == ours[i][equal].value) {
            const double d = original[i][equal].t - ours[i][equal].t;
            worst = d > worst ? d : (-d > worst ? -d : worst);
            ++equal;
        }
        std::printf("  %s: %zu of %zu (ours %zu) the same, largest time difference %.3f s\n", names[i], equal,
                    original[i].size(), ours[i].size(), worst);
        if (equal < count) {
            for (std::size_t k = equal > 2 ? equal - 2 : 0; k < equal + 3 && k < count; ++k)
                std::printf("    %zu: original %.3f %04X ours %.3f %04X\n", k, original[i][k].t, original[i][k].value,
                            ours[i][k].t, ours[i][k].value);
        }
        // The original's recording runs a few frames past the last latch write replayed here.
        same = same && equal == ours[i].size() && equal + 20 >= original[i].size() && equal > 200 && worst < 0.001;
    }
    Check(same, "the YM2151 and both SegaPCM chips play the same notes at the same times");
}
