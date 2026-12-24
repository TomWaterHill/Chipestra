// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "namco_system2_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/system2/namco_system2_machine.h"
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
#include <cstring>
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
    cmd.Kind = track.IsEffect ? MusicCommandKind::Effect : MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(std::strtoul(track.Command.c_str(), nullptr, 0));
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

const char* const kXmls[] = {"finallapjc.xml", "ordynej.xml", "valkyrie.xml", "dirtfoxj.xml", "metlhawkj.xml", "starbladj.xml", "winrun.xml", "winrungp.xml",
                             "burnforc.xml", "dsaberj.xml"};

}  // namespace

void NamcoSystem2MachineIsRegistered() {
    std::printf("NamcoSystem2MachineIsRegistered\n");
    const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId("NAMCO_SYSTEM2"));
    Check(def != nullptr, "catalog: the System 2 board is registered in the default MachineRegistry");
    if (def != nullptr) {
        Check(def->Category == MachineCategory::Arcade, "catalog: the board is an arcade board");
        Check(def->Manufacturer == "Namco", "catalog: the board's manufacturer is Namco");
    }
}

void NamcoSystem2RealRomEveryListedTrackSounds() {
    std::printf("NamcoSystem2RealRomEveryListedTrackSounds\n");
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
            // Some requests start sounding only after a silent introduction: look up to 30 seconds, a second at a time.
            float peak = 0.0f;
            for (int second = 0; second < 30 && peak <= 0.001f; ++second) {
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

void NamcoSystem2RealRomEffectsSoundThroughTheC140() {
    std::printf("NamcoSystem2RealRomEffectsSoundThroughTheC140\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    // The sound effects of these boards are played by the C140 (the songs by the YM2151): each listed effect track whose
    // C140 voices carry a signal after the volume routing is counted.
    for (const char* xml : kXmls) {
        auto built = Build(xml);
        if (!built) {
            std::printf("  SKIP: %s (ROM set not found)\n", xml);
            continue;
        }
        std::size_t effects = 0;
        std::size_t audible = 0;
        for (const TrackDefinition& track : built->definition.Tracks) {
            if (!track.IsEffect || effects >= 12) continue;
            ++effects;
            Send(*built->machine, track);
            LogicalChannelSink sink;
            float peak = 0.0f;
            for (std::uint64_t b = 0; b < 3 * kBlocksPerSecond; ++b) {
                sink.ClearAll();
                built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
                for (const LogicalChannel& channel : built->machine->LogicalChannels()) {
                    if (channel.DeviceName != "C140") continue;
                    const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
                    for (std::size_t i = 0; i < buf.Size(); ++i) peak = std::max(peak, std::fabs(buf[i]) * channel.RoutingGain);
                }
            }
            if (peak > 0.01f) ++audible;
        }
        char label[128];
        std::snprintf(label, sizeof(label), "%s: the effect tracks sound through the C140 (%zu of %zu)", xml, audible, effects);
        Check(effects >= 5 && audible * 2 >= effects, label);
    }
}

void NamcoSystem2RealRomSwitchingSongsMatchesAFreshMachine() {
    std::printf("NamcoSystem2RealRomSwitchingSongsMatchesAFreshMachine\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    auto first = Build("ordynej.xml");
    auto second = Build("ordynej.xml");
    if (!first || !second) {
        std::printf("  SKIP: ordynej.xml (ROM set not found)\n");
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

void NamcoSystem2MatchesTheOriginalWrites() {
    std::printf("NamcoSystem2MatchesTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    // The recordings are of request 03 sent to the running original, 2.4 seconds of the YM2151 (Y) and C140 (C) writes.
    const char* const games[] = {"finallapjc", "ordynej", "valkyrie", "dirtfoxj", "metlhawkj", "starbladj", "winrun"};
    for (const char* game : games) {
        const std::filesystem::path record = ReferenceFolder("namco_system2", "", "real_game") / (std::string(game) + "_03.txt");
        std::ifstream in(record);
        if (!in.good()) {
            std::printf("  SKIP: %s (no record)\n", game);
            continue;
        }
        std::vector<std::pair<unsigned, unsigned>> originalYm, originalC140;
        std::string line;
        while (std::getline(in, line)) {
            char kind = 0;
            double t = 0.0;
            unsigned a = 0, v = 0;
            if (std::sscanf(line.c_str(), "%c %lf %x %x", &kind, &t, &a, &v) != 4) continue;
            if (kind == 'Y') originalYm.emplace_back(a, v);
            else originalC140.emplace_back(a & 0x1ffu, v);
        }
        auto built = Build((std::string(game) + ".xml").c_str());
        if (!built) {
            std::printf("  SKIP: %s.xml (ROM set not found)\n", game);
            continue;
        }
        auto* board = dynamic_cast<NamcoSystem2Machine*>(built->machine.get());
        Check(board != nullptr, "the machine is a System 2 board");
        if (board == nullptr) continue;
        std::vector<std::pair<unsigned, unsigned>> ym, c140;
        board->SetWriteObserverForTest([&](bool isYm, std::uint16_t offset, std::uint8_t value, std::uint64_t) {
            if (isYm) ym.emplace_back(0x4000u + offset, value);
            else c140.emplace_back(offset & 0x1ffu, value);
        });
        MusicCommand cmd;
        cmd.Kind = MusicCommandKind::Raw;
        cmd.Value = 0x03;
        built->machine->SendCommand(cmd);
        for (std::uint64_t done = 0; done < 2.5 * 192000; done += Mixer::kBlockSizeFrames) {
            built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
        }
        char label[160];
        Check(originalYm.size() > 100, "(precondition) the record has YM2151 writes");
        std::snprintf(label, sizeof(label), "%s: the YM2151 writes are the original's, in the same order", game);
        Check(ym.size() >= originalYm.size(), label);
        ym.resize(std::min(ym.size(), originalYm.size()));
        Check(ym == originalYm, label);
        std::snprintf(label, sizeof(label), "%s: the C140 writes are the original's, in the same order", game);
        Check(c140.size() >= originalC140.size(), label);
        c140.resize(std::min(c140.size(), originalC140.size()));
        Check(c140 == originalC140, label);
    }
}

void NamcoSystem2BurningForceAndDragonSaberMatchTheOriginalWrites() {
    std::printf("NamcoSystem2BurningForceAndDragonSaberMatchTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    if (!EnvOrNull("CHIPESTRA_REFERENCE_DIR")) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    // Recordings of effect-slot songs sent to the running original: every YM2151 (Y) write and every C140 voice register
    // (C, below 0x180) write after the request. The registers above are the interrupt timer, whose phase differs. `high` 1
    // is a Dragon Spirit arrange song of Dragon Saber (command number 0x1NN, recorded as <game>_ANN).
    struct Case { const char* game; std::uint8_t command; std::uint8_t high; };
    const Case cases[] = {{"burnforc", 0x1b, 0}, {"burnforc", 0x36, 0}, {"dsaberj", 0x21, 0}, {"dsaberj", 0x09, 0},
                          {"dsaberj", 0x21, 1}, {"dsaberj", 0x26, 1}};
    for (const Case& c : cases) {
        char name[64];
        std::snprintf(name, sizeof(name), "%s_%c%02x.txt", c.game, c.high != 0 ? 'A' : 'E', c.command);
        std::ifstream in(ReferenceFolder("namco_system2", "", "real_game") / name);
        if (!in.good()) {
            std::printf("  SKIP: %s (no record)\n", name);
            continue;
        }
        std::vector<std::pair<unsigned, unsigned>> originalYm, originalC140;
        std::string line;
        while (std::getline(in, line)) {
            char kind = 0;
            double t = 0.0;
            unsigned a = 0, v = 0;
            if (std::sscanf(line.c_str(), "%c %lf %x %x", &kind, &t, &a, &v) != 4) continue;
            if (kind == 'Y') originalYm.emplace_back(a, v);
            else if ((a & 0x1ffu) < 0x180u) originalC140.emplace_back(a & 0x1ffu, v);
        }
        auto built = Build((std::string(c.game) + ".xml").c_str());
        if (!built) {
            std::printf("  SKIP: %s.xml (ROM set not found)\n", c.game);
            continue;
        }
        auto* board = dynamic_cast<NamcoSystem2Machine*>(built->machine.get());
        Check(board != nullptr, "the machine is a System 2 board");
        if (board == nullptr) continue;
        std::vector<std::pair<unsigned, unsigned>> ym, c140;
        board->SetWriteObserverForTest([&](bool isYm, std::uint16_t offset, std::uint8_t value, std::uint64_t) {
            if (isYm) ym.emplace_back(0x4000u + offset, value);
            else if ((offset & 0x1ffu) < 0x180u) c140.emplace_back(offset & 0x1ffu, value);
        });
        MusicCommand cmd;
        cmd.Kind = MusicCommandKind::Effect;
        cmd.Value = c.command;
        cmd.High = c.high;
        built->machine->SendCommand(cmd);
        for (std::uint64_t done = 0; done < 4.1 * 192000; done += Mixer::kBlockSizeFrames) {
            built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
        }
        char label[160];
        Check(originalYm.size() > 1000, "(precondition) the record has YM2151 writes");
        std::snprintf(label, sizeof(label), "%s %02x: the YM2151 writes are the original's, in the same order", c.game, c.command);
        Check(ym.size() >= originalYm.size(), label);
        ym.resize(std::min(ym.size(), originalYm.size()));
        Check(ym == originalYm, label);
        std::snprintf(label, sizeof(label), "%s %02x: the C140 voice writes are the original's, in the same order", c.game, c.command);
        Check(c140.size() >= originalC140.size(), label);
        c140.resize(std::min(c140.size(), originalC140.size()));
        Check(c140 == originalC140, label);
    }
}

void NamcoSystem21SuzukaEffectsMatchTheOriginalWrites() {
    std::printf("NamcoSystem21SuzukaEffectsMatchTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    // The game asks its sound program for effects through the second request slot (the numbers the running game writes
    // there are 0x10, 0x20, 0x30 and 0x50). The recordings are of effect 0x20 and 0x10 written into that slot of the running original.
    for (const unsigned effect : {0x20u, 0x10u}) {
        char name[64];
        std::snprintf(name, sizeof(name), "winrungp_e%02x.txt", effect);
        const std::filesystem::path record = ReferenceFolder("namco_s2", "", "out") / name;
        std::ifstream in(record);
        if (!in.good()) {
            std::printf("  SKIP: %s (no record)\n", name);
            continue;
        }
        std::vector<std::pair<unsigned, unsigned>> originalC140;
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
            if (!injected || std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &a, &v) != 5) continue;
            if (kind == 'C') originalC140.emplace_back(a & 0x1ffu, v);
        }
        auto built = Build("winrungp.xml");
        if (!built) {
            std::printf("  SKIP: winrungp.xml (ROM set not found)\n");
            return;
        }
        auto* board = dynamic_cast<NamcoSystem2Machine*>(built->machine.get());
        Check(board != nullptr, "the machine is a System 2 board");
        if (board == nullptr) return;
        std::vector<std::pair<unsigned, unsigned>> c140;
        board->SetWriteObserverForTest([&](bool isYm, std::uint16_t offset, std::uint8_t value, std::uint64_t) {
            if (!isYm) c140.emplace_back(offset & 0x1ffu, value);
        });
        MusicCommand cmd;
        cmd.Kind = MusicCommandKind::Effect;
        cmd.Value = static_cast<std::uint8_t>(effect);
        built->machine->SendCommand(cmd);
        for (std::uint64_t done = 0; done < 3 * 192000; done += Mixer::kBlockSizeFrames) {
            built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
        }
        const std::size_t n = std::min<std::size_t>({c140.size(), originalC140.size(), 2000});
        std::size_t firstDifference = n;
        for (std::size_t i = 0; i < n; ++i) {
            if (c140[i] != originalC140[i]) {
                firstDifference = i;
                break;
            }
        }
        if (firstDifference < n) std::printf("  effect 0x%X: first C140 difference at write %zu\n", effect, firstDifference);
        Check(originalC140.size() > 500, "(precondition) the record has C140 writes");
        Check(n >= 500, "enough C140 writes to compare");
        Check(firstDifference == n, "the C140 writes are the original's, in the same order");
    }
}

// The race music of Winning Run: Suzuka Grand Prix is requested through a third slot of the dual-port RAM; the first
// YM2151 writes must be the running original's (the sound program also reads parameters the game updates every frame, which
// the Machine keeps constant, so only the start of the music is compared).
void NamcoSystem21SuzukaRaceMusicMatchesTheOriginalWrites() {
    std::printf("NamcoSystem21SuzukaRaceMusicMatchesTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    const std::filesystem::path record = ReferenceFolder("namco_s2", "", "out") / "winrungp_play.txt";
    std::ifstream in(record);
    if (!in.good()) {
        std::printf("  SKIP: winrungp_play.txt (no record)\n");
        return;
    }
    std::vector<std::pair<unsigned, unsigned>> original;
    std::string line;
    while (std::getline(in, line)) {
        char kind = 0;
        double t = 0.0;
        unsigned frame = 0, a = 0, v = 0;
        // The race starts at 69.23 s of the recording; the music's first YM2151 write is at 71.22 s.
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &a, &v) == 5 && kind == 'Y' && t > 71.0) original.emplace_back(a, v);
    }
    Check(original.size() > 1000, "(precondition) the record has the race music's YM2151 writes");
    auto built = Build("winrungp.xml");
    if (!built) {
        std::printf("  SKIP: winrungp.xml (ROM set not found)\n");
        return;
    }
    auto* board = dynamic_cast<NamcoSystem2Machine*>(built->machine.get());
    Check(board != nullptr, "the machine is a System 2 board");
    if (board == nullptr) return;
    std::vector<std::pair<unsigned, unsigned>> ym;
    board->SetWriteObserverForTest([&](bool isYm, std::uint16_t offset, std::uint8_t value, std::uint64_t) {
        if (isYm) ym.emplace_back(0x4000u + offset, value);
    });
    const TrackDefinition* race = nullptr;
    for (const TrackDefinition& track : built->definition.Tracks) {
        if (track.Id == "R02") race = &track;
    }
    Check(race != nullptr, "winrungp.xml lists the race music track");
    if (race == nullptr) return;
    Send(*built->machine, *race);
    LogicalChannelSink sink;
    float peak = 0.0f;
    for (std::uint64_t done = 0; done < 8 * 192000; done += Mixer::kBlockSizeFrames) {
        sink.ClearAll();
        built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
        for (const LogicalChannel& channel : built->machine->LogicalChannels()) {
            const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
            for (std::size_t i = 0; i < buf.Size(); ++i) peak = std::max(peak, std::fabs(buf[i] * channel.RoutingGain));
        }
    }
    Check(peak > 0.02f, "the race music is audible");
    // Skip the boot writes of the sound program (before the music) and compare from the music's first write.
    std::size_t start = 0;
    while (start + 1 < ym.size() && !(ym[start].first == 0x4001 && ym[start].second == 0xFA)) ++start;
    Check(start + 150 < ym.size(), "the machine wrote the music's YM2151 writes");
    std::size_t orig = 0;
    while (orig + 1 < original.size() && !(original[orig].first == 0x4001 && original[orig].second == 0xFA)) ++orig;
    constexpr std::size_t kCompared = 150;
    std::size_t same = 0;
    for (std::size_t i = 0; i < kCompared && start + i < ym.size() && orig + i < original.size(); ++i) {
        if (ym[start + i] == original[orig + i]) ++same;
    }
    std::printf("  first %zu music writes identical: %zu\n", kCompared, same);
    Check(same == kCompared, "the first writes of the race music are the original's");
}
