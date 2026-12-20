// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "namco_nb1_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/nb1/namco_nb1_machine.h"
#include "machine_registry.h"
#include "mixer.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "chipestra_abi.h"
#include "xml_definition_parser.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::optional<std::string> EnvOrNull(const char* name) {
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, name) != 0 || buffer == nullptr) return std::nullopt;
    std::string value = buffer;
    std::free(buffer);
#else
    const char* v = std::getenv(name);
    std::string value = v != nullptr ? v : "";
#endif
    if (value.empty()) return std::nullopt;
    return value;
}

struct Built {
    GameDefinition definition;
    std::unique_ptr<IMachine> machine;
};

std::optional<Built> Build(const char* xmlName) {
    const auto romRoot = EnvOrNull("CHIPESTRA_ROM_ROOT");
    if (!romRoot) return std::nullopt;
    const auto path = FindDefinitionXml(xmlName);
    if (!path) return std::nullopt;
    std::ifstream in(*path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    if (parsed.Status != XmlParseStatus::Ok) return std::nullopt;
    const ResourceResolver resolver{std::filesystem::path(*romRoot)};
    const ResourceResolutionResult res = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (!res.Ok) return std::nullopt;
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine), VariantId(parsed.Definition.Variant), res.Resources);
    if (!machine) return std::nullopt;
    machine->Initialize();
    return Built{parsed.Definition, std::move(machine)};
}

void Send(IMachine& machine, const TrackDefinition& track) {
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(std::strtoul(track.Command.c_str(), nullptr, 0));
    cmd.High = static_cast<std::uint8_t>(std::strtoul(track.Command.c_str(), nullptr, 0) >> 8);
    cmd.Auxiliary = track.IsControlCommand ? 0x80 : 0x00;
    machine.SendCommand(cmd);
}

constexpr std::uint64_t kBlocksPerSecond = 192000 / Mixer::kBlockSizeFrames;

std::vector<float> RenderWeighted(IMachine& machine, LogicalChannelSink& sink, std::uint64_t blocks) {
    std::vector<float> out;
    for (std::uint64_t b = 0; b < blocks; ++b) {
        sink.ClearAll();
        machine.Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
        for (const LogicalChannel& channel : machine.LogicalChannels()) {
            const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
            for (std::size_t i = 0; i < buf.Size(); ++i) out.push_back(buf[i] * channel.RoutingGain);
        }
    }
    return out;
}

const char* const kXmls[] = {"nebulrayj.xml", "outfxiesj.xml", "machbrkrj.xml", "tekkenjb.xml", "souledgeja.xml", "ridgeracj.xml", "ridgera2j.xml", "raveracej.xml"};

}  // namespace

void NamcoNb1MachineIsRegistered() {
    std::printf("NamcoNb1MachineIsRegistered\n");
    const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId("NAMCO_NB1"));
    Check(def != nullptr, "catalog: the NB-1 board is registered in the default MachineRegistry");
    Check(DefaultMachineRegistry().Find(MachineId("NAMCO_SYSTEM11")) != nullptr, "catalog: System 11 is registered");
    Check(DefaultMachineRegistry().Find(MachineId("NAMCO_SYSTEM22")) != nullptr, "catalog: System 22 is registered");
    if (def != nullptr) {
        Check(def->Category == MachineCategory::Arcade, "catalog: the board is an arcade board");
        Check(def->Manufacturer == "Namco", "catalog: the board's manufacturer is Namco");
    }
}

void NamcoNb1RealRomEveryListedTrackSounds() {
    std::printf("NamcoNb1RealRomEveryListedTrackSounds\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    for (const char* xml : kXmls) {
        auto built = Build(xml);
        if (!built) {
            std::printf("  SKIP: %s (ROM set not found)\n", xml);
            continue;
        }
        LogicalChannelSink sink;
        std::size_t songs = 0;
        for (const TrackDefinition& track : built->definition.Tracks) {
            if (track.IsControlCommand) continue;
            Send(*built->machine, track);
            float peak = 0.0f;
            for (int second = 0; second < 12 && peak <= 0.001f; ++second) {
                const std::vector<float> samples = RenderWeighted(*built->machine, sink, kBlocksPerSecond);
                for (const float x : samples) peak = std::max(peak, std::fabs(x));
            }
            char label[128];
            std::snprintf(label, sizeof(label), "%s: track %s sounds", xml, track.Id.c_str());
            Check(peak > 0.001f, label);
            ++songs;
        }
        Check(songs >= 2, "the XML lists at least two tracks");
    }
}

void NamcoNb1RealRomSwitchingSongsMatchesAFreshMachine() {
    std::printf("NamcoNb1RealRomSwitchingSongsMatchesAFreshMachine\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    auto first = Build("nebulrayj.xml");
    auto second = Build("nebulrayj.xml");
    if (!first || !second) {
        std::printf("  SKIP: nebulrayj.xml (ROM set not found)\n");
        return;
    }
    std::vector<const TrackDefinition*> tracks;
    for (const TrackDefinition& track : first->definition.Tracks) {
        if (!track.IsControlCommand) tracks.push_back(&track);
    }
    Check(tracks.size() >= 2, "the XML lists two songs");
    if (tracks.size() < 2) return;
    LogicalChannelSink sinkA, sinkB;
    Send(*first->machine, *tracks[0]);
    RenderWeighted(*first->machine, sinkA, kBlocksPerSecond);
    Send(*first->machine, *tracks[1]);
    const std::vector<float> after = RenderWeighted(*first->machine, sinkA, 2 * kBlocksPerSecond);
    Send(*second->machine, *tracks[1]);
    const std::vector<float> alone = RenderWeighted(*second->machine, sinkB, 2 * kBlocksPerSecond);
    Check(after == alone, "a request after another request gives the same output as the request on a fresh machine");
}

// Compares the C352 writes of the board with the record of the running original after the request was written into its mailbox.
static void CompareWithTheOriginal(const char* xml, const char* recordName, unsigned request, std::size_t compareCount) {
    std::printf("  %s request 0x%X\n", xml, request);
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    // The record is the C352 writes of the running original after request 0x7C was written into its sound mailbox. The
    // original was playing its attract mode already, so only the writes up to the first voice the other sound uses are compared.
    const std::filesystem::path record = std::filesystem::path(*referenceDir) / "namco_nb1" / "out" / recordName;
    std::ifstream in(record);
    if (!in.good()) {
        std::printf("  SKIP: no record\n");
        return;
    }
    std::vector<std::pair<unsigned, unsigned>> original;
    std::string line;
    bool injected = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line[0] == '#') {
            injected = true;
            continue;
        }
        char kind = 0;
        double t = 0.0;
        unsigned frame = 0, a = 0, v = 0;
        if (!injected || std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &a, &v) != 5 || kind != 'C') continue;
        const unsigned offset = (a - 0x2000u) >> 1;
        if (offset == 0x202) continue;  // the periodic key-on/key-off execute writes
        original.emplace_back(offset, v);
    }
    Check(original.size() > 200 || original.size() >= compareCount, "(precondition) the record has C352 writes");
    auto built = Build(xml);
    if (!built) {
        std::printf("  SKIP: the ROM set not found)\n");
        return;
    }
    auto* board = dynamic_cast<NamcoNb1Machine*>(built->machine.get());
    Check(board != nullptr, "the machine is a board of this family");
    if (board == nullptr) return;
    std::vector<std::pair<unsigned, unsigned>> mine;
    board->SetWriteObserverForTest([&](std::uint32_t offset, std::uint16_t value, std::uint16_t, std::uint64_t) {
        if (offset != 0x202) mine.emplace_back(offset, value);
    });
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(request & 0xFF);
    cmd.High = static_cast<std::uint8_t>(request >> 8);
    built->machine->SendCommand(cmd);
    for (std::uint64_t done = 0; done < 8 * 192000; done += Mixer::kBlockSizeFrames) {
        built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
    }
    // The original plays its own sounds at the same time as the requested one: only the registers of the voices the
    // requested sound uses are compared.
    {
        std::vector<bool> used(0x400, false);
        for (std::size_t i = 0; i < std::min<std::size_t>(mine.size(), compareCount); ++i) used[mine[i].first < 0x200 ? mine[i].first >> 3 : mine[i].first & 0x3FF] = true;
        std::vector<std::pair<unsigned, unsigned>> kept;
        for (const auto& w : original) {
            if (used[w.first < 0x200 ? w.first >> 3 : w.first & 0x3FF]) kept.push_back(w);
        }
        original.swap(kept);
        // The voices may have been playing an earlier sound that the original stops first: start at the first register
        // write the board makes.
        std::size_t start = 0;
        while (start < original.size() && !mine.empty() && original[start] != mine[0]) ++start;
        if (start < original.size()) original.erase(original.begin(), original.begin() + static_cast<std::ptrdiff_t>(start));
    }
    const std::size_t n = std::min<std::size_t>({mine.size(), original.size(), compareCount});
    std::size_t firstDifference = n;
    for (std::size_t i = 0; i < n; ++i) {
        if (mine[i] != original[i]) {
            firstDifference = i;
            break;
        }
    }
    if (firstDifference < n) {
        for (std::size_t i = 0; i < 12 && i < mine.size(); ++i) std::printf("    mine %03X=%04X original %03X=%04X\n", mine[i].first, mine[i].second, original[i].first, original[i].second);
        std::printf("  first difference at write %zu: mine %03X=%04X, original %03X=%04X\n", firstDifference, mine[firstDifference].first, mine[firstDifference].second,
                    original[firstDifference].first, original[firstDifference].second);
    }
    std::printf("    compared %zu writes (board %zu, original %zu)\n", n, mine.size(), original.size());
    Check(n >= compareCount - 10, "enough writes to compare");
    Check(firstDifference == n, "the C352 writes are the original's, in the same order");
}

void NamcoNb1MatchesTheOriginalWrites() {
    std::printf("NamcoNb1MatchesTheOriginalWrites\n");
    CompareWithTheOriginal("nebulrayj.xml", "nebulrayj_s4000.txt", 0x7C, 260);
    CompareWithTheOriginal("machbrkrj.xml", "machbrkrj_s4003.txt", 0x03, 260);
    CompareWithTheOriginal("outfxiesj.xml", "outfxiesj_s4003.txt", 0x03, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_sC3.txt", 0xC3, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t116.txt", 0x116, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t117.txt", 0x117, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t141.txt", 0x141, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t103.txt", 0x103, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t102.txt", 0x102, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t003.txt", 0x03, 150);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t00E.txt", 0x0E, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t001.txt", 0x01, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t149.txt", 0x149, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t14D.txt", 0x14D, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t073.txt", 0x73, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t02C.txt", 0x2C, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t112.txt", 0x112, 260);
    CompareWithTheOriginal("tekkenjb.xml", "tekkenjb_t000.txt", 0x0, 260);
    CompareWithTheOriginal("souledgeja.xml", "souledgeja_sD0.txt", 0xD0, 260);
    CompareWithTheOriginal("ridgeracj.xml", "ridgeracj_s5019.txt", 0x19, 260);
    CompareWithTheOriginal("ridgera2j.xml", "ridgera2j_s5002.txt", 0x02, 260);
    CompareWithTheOriginal("raveracej.xml", "raveracej_s504D.txt", 0x4D, 260);
}

// The speed of a song: the key-ons (a write of the C352 flags register with bit 14) of a sound requested of the running
// original, with their times, against the board's. The original was playing its attract mode at the same time, so only
// the voices that the sound uses are listed where it overlaps.
static void CompareKeyOnTimes(const char* xml, const char* recordName, unsigned request, double seconds) {
    std::printf("  %s request 0x%X, %.0f s\n", xml, request, seconds);
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the tempo is not compared with the real game's\n");
        return;
    }
    std::ifstream in(std::filesystem::path(*referenceDir) / "namco_nb1" / "real_game" / recordName);
    if (!in.good()) {
        std::printf("  SKIP: no record\n");
        return;
    }
    std::vector<std::pair<double, unsigned>> original;
    std::string line;
    while (std::getline(in, line)) {
        double t = 0.0;
        unsigned offset = 0;
        if (!line.empty() && line[0] != '#' && std::sscanf(line.c_str(), "%lf %x", &t, &offset) == 2) original.emplace_back(t, offset);
    }
    auto built = Build(xml);
    if (!built) {
        std::printf("  SKIP: the ROM set not found\n");
        return;
    }
    auto* board = dynamic_cast<NamcoNb1Machine*>(built->machine.get());
    Check(board != nullptr, "the machine is a board of this family");
    if (board == nullptr) return;
    std::vector<std::pair<double, unsigned>> mine;
    std::uint64_t base = 0;
    board->SetWriteObserverForTest([&](std::uint32_t offset, std::uint16_t value, std::uint16_t, std::uint64_t cycle) {
        if (offset < 0x200 && (offset & 7) == 3 && (value & 0x4000) != 0) {
            mine.emplace_back(static_cast<double>(cycle - base) / static_cast<double>(NamcoNb1Machine::kNb1.mcuCycleHz), offset);
        }
    });
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(request & 0xFF);
    cmd.High = static_cast<std::uint8_t>(request >> 8);
    built->machine->SendCommand(cmd);
    base = board->McuCyclesForTest();
    for (std::uint64_t done = 0; done < static_cast<std::uint64_t>(seconds * 192000); done += Mixer::kBlockSizeFrames) {
        built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
    }
    // Only the voices that the original's list has (the original's attract mode keys other voices at the same time).
    {
        std::vector<bool> listed(0x200, false);
        for (const auto& k : original) listed[k.second & 0x1FF] = true;
        mine.erase(std::remove_if(mine.begin(), mine.end(), [&](const auto& k) { return !listed[k.second & 0x1FF]; }), mine.end());
    }
    // The board may have started a moment before or after the original (the original's request is taken at a frame):
    // compare the times relative to the first key-on.
    mine.erase(std::remove_if(mine.begin(), mine.end(), [&](const auto& k) { return k.first >= seconds - 0.5; }), mine.end());
    original.erase(std::remove_if(original.begin(), original.end(), [&](const auto& k) { return k.first >= seconds - 0.5; }), original.end());
    char label[160];
    std::snprintf(label, sizeof(label), "%s: the song has the original's number of key-ons (%zu of %zu)", xml, mine.size(), original.size());
    Check(mine.size() == original.size() && !mine.empty(), label);
    const std::size_t n = std::min(mine.size(), original.size());
    std::size_t voiceMismatches = 0;
    double worst = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        if (mine[i].second != original[i].second) ++voiceMismatches;
        worst = std::max(worst, std::fabs((mine[i].first - mine[0].first) - (original[i].first - original[0].first)));
    }
    std::snprintf(label, sizeof(label), "%s: the key-ons are on the original's voices, in order (%zu differ)", xml, voiceMismatches);
    Check(voiceMismatches == 0, label);
    std::snprintf(label, sizeof(label), "%s: the key-ons keep the original's tempo (worst time difference %.3f s)", xml, worst);
    Check(worst < 0.02, label);
}

void NamcoNb1KeepsTheOriginalsTempo() {
    std::printf("NamcoNb1KeepsTheOriginalsTempo\n");
    CompareKeyOnTimes("nebulrayj.xml", "nebulrayj_04_keyons.txt", 0x04, 7.5);
    CompareKeyOnTimes("outfxiesj.xml", "outfxiesj_73_keyons.txt", 0x73, 25.5);
}
