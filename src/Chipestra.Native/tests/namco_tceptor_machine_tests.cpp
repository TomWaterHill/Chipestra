// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "namco_tceptor_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/tceptor/namco_tceptor_machine.h"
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
#include <functional>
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

std::optional<Built> Build(const char* xmlName, const std::function<void(NamcoTceptorMachine&)>& beforeInitialize = {}) {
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
    if (beforeInitialize) {
        auto* board = dynamic_cast<NamcoTceptorMachine*>(machine.get());
        if (board == nullptr) return std::nullopt;
        beforeInitialize(*board);
    }
    machine->Initialize();
    return Built{parsed.Definition, std::move(machine)};
}

void Send(IMachine& machine, const TrackDefinition& track) {
    MusicCommand cmd;
    cmd.Kind = track.IsEffect ? MusicCommandKind::Effect : MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(std::strtoul(track.Command.c_str(), nullptr, 0));
    cmd.Auxiliary = track.Auxiliary;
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

const char* const kXmls[] = {"tceptor.xml", "tceptor2.xml"};

}  // namespace

void NamcoTceptorMachineIsRegistered() {
    std::printf("NamcoTceptorMachineIsRegistered\n");
    const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId("NAMCO_TCEPTOR"));
    Check(def != nullptr, "catalog: the Thunder Ceptor board is registered in the default MachineRegistry");
    if (def != nullptr) {
        Check(def->Category == MachineCategory::Arcade, "catalog: the board is an arcade board");
        Check(def->Manufacturer == "Namco", "catalog: the board's manufacturer is Namco");
    }
}

void NamcoTceptorRealRomEveryListedTrackSounds() {
    std::printf("NamcoTceptorRealRomEveryListedTrackSounds\n");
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
            const std::vector<float> samples = RenderWeighted(*built->machine, sink, 2 * kBlocksPerSecond);
            // The DAC's idle level is a constant; a track sounds when the output changes.
            float lo = 1e9f, hi = -1e9f;
            for (const float x : samples) {
                lo = std::min(lo, x);
                hi = std::max(hi, x);
            }
            char label[128];
            std::snprintf(label, sizeof(label), "%s: track %s sounds", xml, track.Id.c_str());
            Check(hi - lo > 0.01f, label);
            ++songs;
        }
        Check(songs >= 20, "the XML lists at least twenty tracks");
    }
}

void NamcoTceptorRealRomSwitchingSongsMatchesAFreshMachine() {
    std::printf("NamcoTceptorRealRomSwitchingSongsMatchesAFreshMachine\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    auto first = Build("tceptor.xml");
    auto second = Build("tceptor.xml");
    if (!first || !second) {
        std::printf("  SKIP: tceptor.xml (ROM set not found)\n");
        return;
    }
    std::vector<const TrackDefinition*> tracks;
    for (const TrackDefinition& track : first->definition.Tracks) {
        if (!track.IsControlCommand && !track.IsEffect) tracks.push_back(&track);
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

void NamcoTceptorMatchesTheOriginalWrites() {
    std::printf("NamcoTceptorMatchesTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    const std::filesystem::path record = std::filesystem::path(*referenceDir) / "namco_tceptor" / "real_game" / "att_3s.txt";
    std::ifstream in(record);
    Check(in.good(), "reference record exists");
    if (!in.good()) return;
    std::vector<std::pair<unsigned, unsigned>> originalYm, originalShared;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        char kind = 0;
        double t = 0.0;
        unsigned a = 0, v = 0;
        if (std::sscanf(line.c_str(), "%c %lf %x %x", &kind, &t, &a, &v) != 4) continue;
        (kind == 'Y' ? originalYm : originalShared).emplace_back(a, v);
    }
    std::vector<std::pair<unsigned, unsigned>> ym, shared;
    // The game's own requests in the recording: request 07 in frame 53, its strobe in frames 55 to 56.
    auto built = Build("tceptor.xml", [&](NamcoTceptorMachine& board) {
        board.SetWriteObserverForTest([&](bool isYm, std::uint16_t offset, std::uint8_t value, std::uint64_t) {
            if (isYm) ym.emplace_back(0x2000u + offset, value);
        });
        board.SetSharedWriteObserverForTest([&](std::uint16_t offset, std::uint8_t value, std::uint64_t) {
            shared.emplace_back(0x2000u + offset, value);
        });
        board.ScheduleCus30WriteForTest(53, NamcoTceptorMachine::kCommandValueOffset, 0x07);
        board.ScheduleCus30WriteForTest(55, NamcoTceptorMachine::kCommandFlagOffset, 1);
        board.ScheduleCus30WriteForTest(57, NamcoTceptorMachine::kCommandFlagOffset, 0);
    });
    if (!built) {
        std::printf("  SKIP: tceptor.xml (ROM set not found)\n");
        return;
    }
    // The warm-up run inside Initialize() covers the first second; render up to three seconds in all.
    for (std::uint64_t done = 0; done < 2 * 192000; done += Mixer::kBlockSizeFrames) {
        built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
    }
    // Only the writes up to the recording's end are compared.
    Check(originalYm.size() > 1000, "(precondition) the record has YM2151 writes");
    Check(ym.size() >= originalYm.size(), "the first audio CPU makes at least as many YM2151 writes as the original");
    ym.resize(std::min(ym.size(), originalYm.size()));
    Check(ym == originalYm, "the first audio CPU's YM2151 writes are the original's, in the same order");
    Check(shared.size() >= originalShared.size(), "the HD63701 makes at least as many shared RAM writes as the original");
    shared.resize(std::min(shared.size(), originalShared.size()));
    Check(shared == originalShared, "the HD63701's shared RAM writes are the original's, in the same order");
}

// The second request port (offset 0x3A3, strobe 0x3A2) starts sounds on the second audio CPU's DAC. The record is the DAC
// writes of the running original after the value was written to that port while its attract mode ran.
void NamcoTceptorSecondPortMatchesTheOriginalDacWrites() {
    std::printf("NamcoTceptorSecondPortMatchesTheOriginalDacWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    for (const unsigned value : {0x03u, 0x04u}) {
        char name[64];
        std::snprintf(name, sizeof(name), "tceptor_s2nd%02x.txt", value);
        std::ifstream in(std::filesystem::path(*referenceDir) / "namco_tceptor" / "out" / name);
        if (!in.good()) {
            std::printf("  SKIP: %s (no record)\n", name);
            continue;
        }
        std::vector<unsigned> original;
        std::string line;
        bool injected = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line[0] == '#') {
                injected = true;
                continue;
            }
            char kind = 0;
            double t = 0.0;
            unsigned a = 0, v = 0;
            if (injected && std::sscanf(line.c_str(), "%c %lf %x %x", &kind, &t, &a, &v) == 4 && kind == 'D') original.push_back(v);
        }
        std::vector<unsigned> mine;
        auto built = Build("tceptor.xml", [&](NamcoTceptorMachine& board) {
            board.SetDacObserverForTest([&](std::uint8_t v, std::uint64_t) { mine.push_back(v); });
        });
        if (!built) {
            std::printf("  SKIP: tceptor.xml (ROM set not found)\n");
            return;
        }
        mine.clear();
        MusicCommand cmd;
        cmd.Kind = MusicCommandKind::Raw;
        cmd.Auxiliary = 1;
        cmd.Value = static_cast<std::uint8_t>(value);
        built->machine->SendCommand(cmd);
        for (std::uint64_t done = 0; done < 3 * 192000; done += Mixer::kBlockSizeFrames) {
            built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
        }
        // The board was already making sounds of its own when the request was written (the original's was idle at 0x7F):
        // find where the original's first 64 values after its idle level appear in the board's, and compare from there.
        std::size_t a = 0;
        while (a < original.size() && original[a] == 0x7F) ++a;
        constexpr std::size_t kSignature = 64;
        std::size_t b = 0;
        bool found = false;
        for (; !found && b + kSignature < mine.size() && a + kSignature < original.size(); ++b) {
            found = std::equal(original.begin() + static_cast<std::ptrdiff_t>(a), original.begin() + static_cast<std::ptrdiff_t>(a + kSignature), mine.begin() + static_cast<std::ptrdiff_t>(b));
        }
        --b;
        Check(found, "the board plays the sound the original plays");
        if (!found) continue;
        // The original's recording may hold a few extra writes (a value written by something else between the sample's own);
        // every value of the board's sample must appear in order, with at most two skipped original values between them.
        const std::size_t n = std::min<std::size_t>({original.size() - a, mine.size() - b, 3000});
        std::size_t pointer = a, mismatches = 0, skipped = 0;
        for (std::size_t i = 0; i < n; ++i) {
            std::size_t k = pointer;
            while (k < original.size() && k < pointer + 3 && original[k] != mine[b + i]) ++k;
            if (k < pointer + 3 && k < original.size()) {
                skipped += k - pointer;
                pointer = k + 1;
            } else {
                ++mismatches;
                ++pointer;
            }
        }
        std::printf("  value 0x%02X: %zu of %zu values differ, %zu original values skipped\n", value, mismatches, n, skipped);
        Check(n >= 3000, "enough DAC writes to compare");
        Check(mismatches == 0, "the DAC writes are the original's, in the same order");
    }
}

// The second audio CPU plays a start-up sound after power-on. A song requested after loading must not start over it: the
// DAC stays at its idle level while a song plays (the original's DAC is idle at 0x7F when nothing is requested of it).
void NamcoTceptorDacIsIdleWhileASongPlays() {
    std::printf("NamcoTceptorDacIsIdleWhileASongPlays\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    auto built = Build("tceptor.xml");
    if (!built) {
        std::printf("  SKIP: tceptor.xml (ROM set not found)\n");
        return;
    }
    for (const char* id : {"C07", "C01"}) {
        for (const TrackDefinition& track : built->definition.Tracks) {
            if (track.Id == id) Send(*built->machine, track);
        }
        LogicalChannelSink sink;
        float low = 9.0f, high = -9.0f;
        for (std::uint64_t b = 0; b < 2 * 750; ++b) {
            sink.ClearAll();
            built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
            for (const LogicalChannel& channel : built->machine->LogicalChannels()) {
                if (channel.DeviceName.find("DAC") == std::string::npos) continue;
                const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
                for (std::size_t i = 0; i < buf.Size(); ++i) {
                    low = std::min(low, buf[i]);
                    high = std::max(high, buf[i]);
                }
            }
        }
        char label[96];
        std::snprintf(label, sizeof(label), "track %s: the DAC stays at its idle level (swing %.4f)", id, static_cast<double>(high - low));
        Check(high - low < 0.02f, label);
    }
    // After this song the program holds the DAC at 0x00 for good; the board's output is AC coupled, so that must be silent.
    for (const TrackDefinition& track : built->definition.Tracks) {
        if (track.Id == "C27") Send(*built->machine, track);
    }
    LogicalChannelSink sink;
    float heldPeak = 0.0f;
    for (std::uint64_t b = 0; b < 14 * 750; ++b) {
        sink.ClearAll();
        built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
        if (b < 12 * 750) continue;
        for (const LogicalChannel& channel : built->machine->LogicalChannels()) {
            if (channel.DeviceName.find("DAC") == std::string::npos) continue;
            const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
            for (std::size_t i = 0; i < buf.Size(); ++i) heldPeak = std::max(heldPeak, std::fabs(buf[i]));
        }
    }
    char heldLabel[96];
    std::snprintf(heldLabel, sizeof(heldLabel), "track C27: a DAC held at one value is silent (peak %.4f)", static_cast<double>(heldPeak));
    Check(heldPeak < 0.01f, heldLabel);
}

// The two songs the game plays at its name entry (ranks 1 to 10: 0x0C, ranks 11 to 20: 0x12) loop for as long as the
// entry lasts, about 50 s a loop. The YM2151 key-ons of 60 s (a whole loop and the start of the next) against the original's,
// played after the gameplay song and a stop, the order the game uses.
static void CompareNameEntrySong(const char* xml, const char* setName, const char* trackId, const char* songName, double seconds) {
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    std::ifstream in(std::filesystem::path(*referenceDir) / "namco_tceptor" / "real_game" /
                     (std::string(setName) + "_c" + songName + "_keyons.txt"));
    if (!in.good()) {
        std::printf("  SKIP: no record of %s song %s\n", setName, songName);
        return;
    }
    std::vector<std::pair<double, unsigned>> original;
    std::string line;
    while (std::getline(in, line)) {
        double t = 0.0;
        unsigned v = 0;
        if (!line.empty() && line[0] != '#' && std::sscanf(line.c_str(), "%lf %x", &t, &v) == 2 && t < seconds) original.emplace_back(t, v);
    }
    std::vector<std::pair<double, unsigned>> mine;
    std::uint64_t cycleBase = 0;
    bool registerIsKeyOn = false;
    auto built = Build(xml, [&](NamcoTceptorMachine& board) {
        board.SetWriteObserverForTest([&](bool ym, std::uint16_t offset, std::uint8_t value, std::uint64_t cycle) {
            if (!ym) return;
            if (offset == 0) {
                registerIsKeyOn = value == 0x08;
            } else if (offset == 1 && registerIsKeyOn && (value >> 3) != 0) {
                mine.emplace_back(static_cast<double>(cycle - cycleBase) / 2'048'000.0, value);
            }
        });
    });
    if (!built) {
        std::printf("  SKIP: %s (ROM set not found)\n", xml);
        return;
    }
    for (const TrackDefinition& track : built->definition.Tracks) {
        if (track.Id == trackId) {
            cycleBase = dynamic_cast<NamcoTceptorMachine*>(built->machine.get())->AudioACyclesForTest();
            Send(*built->machine, track);
        }
    }
    for (std::uint64_t b = 0; b < static_cast<std::uint64_t>(seconds + 1.0) * kBlocksPerSecond; ++b) {
        built->machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
    }
    mine.erase(std::remove_if(mine.begin(), mine.end(), [&](const auto& k) { return k.first >= seconds; }), mine.end());
    char label[200];
    std::snprintf(label, sizeof(label), "%s %s: the song has the original's number of key-ons over %.0f s (%zu of %zu)", xml, trackId, seconds, mine.size(), original.size());
    Check(mine.size() == original.size() && !original.empty(), label);
    const std::size_t n = std::min(mine.size(), original.size());
    std::size_t valueMismatches = 0;
    double worst = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        if (mine[i].second != original[i].second) ++valueMismatches;
        worst = std::max(worst, std::fabs(mine[i].first - original[i].first));
    }
    std::snprintf(label, sizeof(label), "%s %s: the key-on values are the original's, in order (%zu differ)", xml, trackId, valueMismatches);
    Check(valueMismatches == 0, label);
    std::snprintf(label, sizeof(label), "%s %s: the key-ons keep the original's timing (worst time difference %.3f s)", xml, trackId, worst);
    Check(worst < 0.03, label);
}

void NamcoTceptorNameEntrySongKeepsRunning() {
    std::printf("NamcoTceptorNameEntrySongKeepsRunning\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    if (!EnvOrNull("CHIPESTRA_REFERENCE_DIR")) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the key-ons are not compared with the real game's\n");
        return;
    }
    CompareNameEntrySong("tceptor.xml", "tceptor", "C12", "12", 60.0);
    CompareNameEntrySong("tceptor.xml", "tceptor", "C0C", "0C", 60.0);
    CompareNameEntrySong("tceptor2.xml", "tceptor2", "C12", "12", 60.0);
    CompareNameEntrySong("tceptor2.xml", "tceptor2", "C0C", "0C", 60.0);
}
