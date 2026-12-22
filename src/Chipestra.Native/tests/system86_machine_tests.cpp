// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "system86_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/system86/namco_system86_machine.h"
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
    cmd.Kind = track.IsEffect ? MusicCommandKind::Effect : MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(std::strtoul(track.Command.c_str(), nullptr, 0));
    cmd.Auxiliary = track.IsControlCommand ? 0x80 : 0x00;
    machine.SendCommand(cmd);
}

constexpr std::uint64_t kBlocksPerSecond = 192000 / Mixer::kBlockSizeFrames;

// Renders `blocks` blocks; every channel's samples weighted by its routing gain at that block.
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

const char* const kXmls[] = {"genpeitd.xml", "rthunder_arcade.xml"};

}  // namespace

void NamcoSystem86MachinesAreRegistered() {
    std::printf("NamcoSystem86MachinesAreRegistered\n");
    for (const char* id : {"NAMCO_SYSTEM86_GENPEI", "NAMCO_SYSTEM86_RTHUNDER"}) {
        const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId(id));
        Check(def != nullptr, "catalog: the System 86 board is registered in the default MachineRegistry");
        if (def != nullptr) {
            Check(def->Category == MachineCategory::Arcade, "catalog: the System 86 board is an arcade board");
            Check(def->Manufacturer == "Namco", "catalog: the System 86 board's manufacturer is Namco");
        }
    }
}

void NamcoSystem86RealRomEveryListedTrackSounds() {
    std::printf("NamcoSystem86RealRomEveryListedTrackSounds\n");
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
            const std::vector<float> samples = RenderWeighted(*built->machine, sink, 3 * kBlocksPerSecond);
            float peak = 0.0f;
            for (const float x : samples) peak = std::max(peak, std::fabs(x));
            char label[128];
            std::snprintf(label, sizeof(label), "%s: track %s sounds", xml, track.Id.c_str());
            Check(peak > 0.001f, label);
            ++songs;
        }
        Check(songs >= 40, "the XML lists at least forty tracks");
    }
}

void NamcoSystem86RealRomSwitchingSongsMatchesAFreshMachine() {
    std::printf("NamcoSystem86RealRomSwitchingSongsMatchesAFreshMachine\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    for (const char* xml : kXmls) {
        auto first = Build(xml);
        auto second = Build(xml);
        if (!first || !second) {
            std::printf("  SKIP: %s (ROM set not found)\n", xml);
            continue;
        }
        std::vector<const TrackDefinition*> tracks;
        for (const TrackDefinition& track : first->definition.Tracks) {
            if (!track.IsControlCommand && !track.IsEffect) tracks.push_back(&track);
        }
        Check(tracks.size() >= 2, "the XML lists two songs");
        if (tracks.size() < 2) continue;
        LogicalChannelSink sinkA, sinkB;
        Send(*first->machine, *tracks[0]);
        RenderWeighted(*first->machine, sinkA, kBlocksPerSecond);
        Send(*first->machine, *tracks[1]);
        const std::vector<float> after = RenderWeighted(*first->machine, sinkA, 2 * kBlocksPerSecond);
        Send(*second->machine, *tracks[1]);
        const std::vector<float> alone = RenderWeighted(*second->machine, sinkB, 2 * kBlocksPerSecond);
        Check(after == alone, "a request after another request gives the same output as the request on a fresh machine");
    }
}

namespace {

struct Recorded {
    std::vector<std::pair<unsigned, unsigned>> ym;   // (register or data port, value), in order
    std::vector<std::pair<unsigned, unsigned>> cus;  // (offset below 0x140, value)
};

Recorded Limit(const std::vector<std::tuple<char, double, unsigned, unsigned>>& all, double seconds) {
    Recorded r;
    for (const auto& [kind, t, a, v] : all) {
        if (t > seconds) continue;
        if (kind == 'Y') r.ym.emplace_back(a, v);
        else if (a < 0x140) r.cus.emplace_back(a, v);
    }
    return r;
}

void CompareWithRecording(const char* xml, const char* recording, std::uint8_t command, double seconds, std::uint8_t auxiliary = 0) {
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    const std::filesystem::path record = ReferenceFolder("namco_s86", "", "real_game") / recording;
    std::ifstream in(record);
    Check(in.good(), "reference record exists");
    if (!in.good()) return;
    auto built = Build(xml);
    if (!built) {
        std::printf("  SKIP: %s (ROM set not found)\n", xml);
        return;
    }
    auto* board = dynamic_cast<NamcoSystem86Machine*>(built->machine.get());
    Check(board != nullptr, "(precondition) the machine is a System 86 board");
    if (board == nullptr) return;

    std::vector<std::tuple<char, double, unsigned, unsigned>> original;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        char kind = 0;
        double t = 0.0;
        unsigned a = 0, v = 0;
        if (line[0] == 'Y') {
            if (std::sscanf(line.c_str(), "%c %lf %u %x", &kind, &t, &a, &v) == 4) original.emplace_back(kind, t, a, v);
        } else if (std::sscanf(line.c_str(), "%c %lf %x %x", &kind, &t, &a, &v) == 4) {
            original.emplace_back(kind, t, a, v);
        }
    }
    std::vector<std::tuple<char, double, unsigned, unsigned>> ours;
    std::uint64_t base = 0;
    bool armed = false;
    board->SetWriteObserverForTest([&](bool ym, std::uint16_t offset, std::uint8_t value, std::uint64_t cycle) {
        if (!armed) return;
        ours.emplace_back(ym ? 'Y' : 'C', static_cast<double>(cycle - base) / 1'536'000.0, offset, value);
    });
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = command;
    cmd.Auxiliary = auxiliary;
    board->SendCommand(cmd);
    base = board->McuCyclesForTest();
    armed = true;
    for (std::uint64_t done = 0; done < static_cast<std::uint64_t>(seconds * 192000.0); done += Mixer::kBlockSizeFrames) {
        board->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
    }
    const Recorded a = Limit(original, seconds);
    const Recorded b = Limit(ours, seconds);
    Check(a.ym.size() > 500, "(precondition) the record has YM2151 writes");
    Check(a.ym == b.ym, "the MCU's YM2151 writes are the original's, in the same order");
    Check(a.cus.size() == b.cus.size(), "the MCU's CUS30 register writes are as many as the original's");
    std::size_t same = 0;
    for (std::size_t i = 0; i < std::min(a.cus.size(), b.cus.size()); ++i) same += a.cus[i] == b.cus[i] ? 1 : 0;
    Check(same * 100 >= a.cus.size() * 98, "at least 98% of the CUS30 register writes are the original's (the rest depend on the game's own requests)");
}

}  // namespace

void NamcoSystem86MatchesTheOriginalWrites() {
    std::printf("NamcoSystem86MatchesTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    CompareWithRecording("rthunder_arcade.xml", "rthunder_bgm86.txt", 0x86, 12.0);
    CompareWithRecording("genpeitd.xml", "genpeitd_bgm82.txt", 0x82, 1.9);
    // Rolling Thunder's own flags 0x08 and 0x10 are written with 3 and 0x0B by the game (the YM2151 writes of the first 3 s).
    CompareWithRecording("rthunder_arcade.xml", "rthunder_f08.txt", 0x08, 3.0, 3);
    CompareWithRecording("rthunder_arcade.xml", "rthunder_f10.txt", 0x10, 3.0, 0x0B);
}
