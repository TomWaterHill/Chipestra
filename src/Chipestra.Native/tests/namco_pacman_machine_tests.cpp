// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "namco_pacman_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/pacman/namco_pacman_machine.h"
#include "devices/nintendo/nes/nes_driver_config.h"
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

const char* RomRootOrNull() {
#if defined(_MSC_VER)
    static std::string value;
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, "CHIPESTRA_ROM_ROOT") != 0 || buffer == nullptr) return nullptr;
    value = buffer;
    std::free(buffer);
    return value.empty() ? nullptr : value.c_str();
#else
    const char* v = std::getenv("CHIPESTRA_ROM_ROOT");
    return (v != nullptr && v[0] != '\0') ? v : nullptr;
#endif
}

struct Game {
    const char* xml;
    std::uint32_t song;       // a request that plays for a long time
    std::uint32_t otherSong;  // another sounding request
    double maxFirstSound;
};
const Game kGames[] = {{"puckman.xml", 1, 15, 0.1}, {"nrallyx.xml", 1, 5, 0.1}};

std::unique_ptr<IMachine> BuildMachine(const char* xmlName) {
    const char* romRoot = RomRootOrNull();
    if (romRoot == nullptr) return nullptr;
    const auto path = FindDefinitionXml(xmlName);
    if (!path) return nullptr;
    std::ifstream in(*path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    if (parsed.Status != XmlParseStatus::Ok) return nullptr;
    const ResourceResolver resolver{std::filesystem::path(romRoot)};
    const ResourceResolutionResult res = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (!res.Ok) return nullptr;
    ResourceResolutionResult resolved = res;
    const std::string driverXml = ExtractDriverElementXml(text.str());
    if (!driverXml.empty()) resolved.Resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(driverXml.begin(), driverXml.end())));
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine), VariantId(parsed.Definition.Variant), resolved.Resources);
    if (machine) machine->Initialize();
    return machine;
}

void SendRaw(IMachine& machine, std::uint32_t value, std::uint32_t number = 0) {
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(value);
    cmd.Auxiliary = static_cast<std::uint8_t>(number);
    machine.SendCommand(cmd);
}

constexpr std::uint64_t kBlocksPerSecond = 192000 / Mixer::kBlockSizeFrames;

// Renders `blocks` blocks and returns every voice's samples, weighted by the channel's routing gain at that block.
std::vector<float> RenderWeighted(IMachine& machine, LogicalChannelSink& sink, std::uint64_t blocks, double* firstAudibleSeconds = nullptr) {
    std::vector<float> out;
    for (std::uint64_t b = 0; b < blocks; ++b) {
        sink.ClearAll();
        machine.Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
        const auto& channels = machine.LogicalChannels();
        float peak = 0.0f;
        for (const LogicalChannel& channel : channels) {
            const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
            for (std::size_t i = 0; i < buf.Size(); ++i) {
                const float x = buf[i] * channel.RoutingGain;
                out.push_back(x);
                peak = std::max(peak, std::fabs(x));
            }
        }
        if (firstAudibleSeconds != nullptr && *firstAudibleSeconds < 0.0 && peak > 0.001f) {
            *firstAudibleSeconds = static_cast<double>(b) / kBlocksPerSecond;
        }
    }
    return out;
}

}  // namespace
namespace {

const char* ReferenceDirOrNull() {
#if defined(_MSC_VER)
    static std::string value;
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, "CHIPESTRA_REFERENCE_DIR") != 0 || buffer == nullptr) return nullptr;
    value = buffer;
    std::free(buffer);
    return value.empty() ? nullptr : value.c_str();
#else
    const char* v = std::getenv("CHIPESTRA_REFERENCE_DIR");
    return (v != nullptr && v[0] != '\0') ? v : nullptr;
#endif
}

struct SoundWrite {
    std::uint8_t reg;
    std::uint8_t value;
    double time;  // seconds after the request
};

// Plays `command` on the Pac-Man board and returns the writes the game's program makes into the sound generator during `seconds`.
std::vector<SoundWrite> RecordTune(const char* xml, std::uint32_t command, std::uint8_t auxiliary, double seconds) {
    std::vector<SoundWrite> writes;
    auto machine = BuildMachine(xml);
    auto* m = dynamic_cast<NamcoPacmanMachine*>(machine.get());
    if (m == nullptr) return writes;
    double requestTime = 0.0;
    m->SetRegisterWriteObserverForTest([&](std::uint16_t offset, std::uint8_t value) {
        writes.push_back({static_cast<std::uint8_t>(offset & 0x1F), value, m->SecondsForTest() - requestTime});
    });
    requestTime = m->SecondsForTest();
    SendRaw(*m, command, auxiliary);

    const std::uint64_t blocks = static_cast<std::uint64_t>(seconds * kBlocksPerSecond);
    for (std::uint64_t b = 0; b < blocks; ++b) m->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);
    return writes;
}

// Compares the sound writes of a request with the recording of the original game (<CHIPESTRA_REFERENCE_DIR>/namco_pacman/real_game/<file>:
// "A" is the game's first write of the request, "B" a write into the sound generator). The original was in the middle of its frame
// when the request came, so the comparison allows the first writes to be shifted against each other.
void ComparePacmanTuneWithTheOriginal(const char* xml, const char* file, std::uint32_t command, std::uint8_t auxiliary, double seconds, std::size_t minimumWrites, int ignoredRegister = -1, std::uint32_t ignoredMask = 0) {
    const char* referenceDir = ReferenceDirOrNull();
    if (RomRootOrNull() == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    if (referenceDir == nullptr) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - %s is not compared with the original game's\n", file);
        return;
    }
    std::ifstream log(ReferenceFolder("namco_pacman", "", "real_game") / file);
    Check(log.good(), "the recording of the original game exists");
    if (!log.good()) return;
    std::vector<SoundWrite> original;
    double requestTime = -1.0;
    std::string line;
    while (std::getline(log, line)) {
        char kind = 0;
        double t = 0.0;
        unsigned frame = 0, addr = 0, value = 0;
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &addr, &value) != 5) continue;
        if (kind == 'A' && requestTime < 0.0) requestTime = t;
        else if (kind == 'B' && requestTime >= 0.0) original.push_back({static_cast<std::uint8_t>(addr & 0x1F), static_cast<std::uint8_t>(value), t - requestTime});
    }
    if (!BuildMachine(xml)) {
        std::printf("  SKIP: %s (ROM set not found)\n", xml);
        return;
    }
    std::vector<SoundWrite> ours = RecordTune(xml, command, auxiliary, seconds);
    // A register of a voice that stays silent (volume 0) may hold a value the game's earlier sounds left in its RAM.
    if (ignoredRegister >= 0 || ignoredMask != 0) {
        const auto ignored = [&](const SoundWrite& w) { return w.reg == ignoredRegister || ((ignoredMask >> w.reg) & 1u) != 0; };
        original.erase(std::remove_if(original.begin(), original.end(), ignored), original.end());
        ours.erase(std::remove_if(ours.begin(), ours.end(), ignored), ours.end());
    }
    std::size_t bestSame = 0, bestShiftA = 0, bestShiftB = 0, bestCount = 0;
    for (std::size_t sa = 0; sa < 120; ++sa) {
        for (std::size_t sb = 0; sb < 120; ++sb) {
            if (sa >= original.size() || sb >= ours.size()) continue;
            const std::size_t count = std::min(original.size() - sa, ours.size() - sb);
            std::size_t same = 0;
            for (std::size_t i = 0; i < count && same == i; ++i) {
                if (original[sa + i].reg == ours[sb + i].reg && original[sa + i].value == ours[sb + i].value) ++same;
            }
            if (same > bestSame) { bestSame = same; bestShiftA = sa; bestShiftB = sb; bestCount = count; }
        }
    }
    double maxDelta = 0.0;
    for (std::size_t i = 0; i < bestSame; ++i) {
        const double delta = (ours[bestShiftB + i].time - ours[bestShiftB].time) - (original[bestShiftA + i].time - original[bestShiftA].time);
        maxDelta = std::max(maxDelta, std::fabs(delta));
    }
    std::printf("  %s: %zu of %zu writes in a row identical (original %zu, ours %zu, shifts %zu/%zu), largest time difference %.4f s\n", file,
                bestSame, bestCount, original.size(), ours.size(), bestShiftA, bestShiftB, maxDelta);
    Check(bestSame >= minimumWrites, "the writes into the sound generator after the request are identical to the original game's, in value and order");
    Check(maxDelta < 0.003, "the writes come at the same times as in the original (within 3 ms)");
}

}  // namespace

void NamcoPacmanMachinesAreRegistered() {
    std::printf("NamcoPacmanMachinesAreRegistered\n");
    const char* ids[] = {"NAMCO_PACMAN", "NAMCO_RALLYX"};
    for (const char* id : ids) {
        const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId(id));
        Check(def != nullptr, "catalog: the board is registered in the default MachineRegistry");
        if (def != nullptr) {
            Check(def->Category == MachineCategory::Arcade, "catalog: the board is an arcade board");
            Check(def->Manufacturer == "Namco", "catalog: the board's manufacturer is Namco");
        }
    }
}

void NamcoPacmanRealRomRequestsSoundAtOnce() {
    std::printf("NamcoPacmanRealRomRequestsSoundAtOnce\n");
    if (RomRootOrNull() == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    for (const Game& game : kGames) {
        auto m = BuildMachine(game.xml);
        if (!m) {
            std::printf("  SKIP: %s (ROM set not found)\n", game.xml);
            continue;
        }
        LogicalChannelSink sink;
        SendRaw(*m, game.song);
        double first = -1.0;
        RenderWeighted(*m, sink, 2 * kBlocksPerSecond, &first);
        std::printf("  %s: first sound at %.3f s\n", game.xml, first);
        Check(first >= 0.0 && first <= game.maxFirstSound, "a request sounds within 0.1 s");
        Check(m->LogicalChannels().size() == 3, "the WSG has three voices");
    }
}

void NamcoPacmanRealRomSwitchingRequestsMatchesAFreshMachine() {
    std::printf("NamcoPacmanRealRomSwitchingRequestsMatchesAFreshMachine\n");
    if (RomRootOrNull() == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    for (const Game& game : kGames) {
        auto fresh = BuildMachine(game.xml);
        if (!fresh) {
            std::printf("  SKIP: %s (ROM set not found)\n", game.xml);
            continue;
        }
        LogicalChannelSink freshSink;
        SendRaw(*fresh, game.otherSong);
        const std::vector<float> alone = RenderWeighted(*fresh, freshSink, 3 * kBlocksPerSecond);
        auto m = BuildMachine(game.xml);
        LogicalChannelSink sink;
        SendRaw(*m, game.song);
        RenderWeighted(*m, sink, 2 * kBlocksPerSecond);
        SendRaw(*m, game.otherSong);
        const std::vector<float> switched = RenderWeighted(*m, sink, 3 * kBlocksPerSecond);
        Check(alone == switched, "a request after another request is bit-identical to the request on a fresh machine");
    }
}

void NamcoPacmanTunesMatchTheOriginalGame() {
    // The first voice's registers (waveform 0x05, frequency 0x10-0x14, volume 0x15): New Rally-X's car-engine sound uses that voice while the car moves.
    constexpr std::uint32_t kVoice0 = (1u << 0x05) | (0x3Fu << 0x10);
    std::printf("NamcoPacmanTunesMatchTheOriginalGame\n");
    const char* xml = "puckman.xml";
    // Music 1 as the game starts it (once), Music 2 as the game plays it in the three coffee-break scenes: it writes the request again at
    // every frame until the scene ends (about 10.0, 8.3 and 8.0 s); both ways give the same writes. Register 0x0F belongs to the silent
    // third voice, which copies a variable the game's own sound effects left behind.
    ComparePacmanTuneWithTheOriginal(xml, "intro.txt", 1, 0, 4.0, 4500);
    ComparePacmanTuneWithTheOriginal(xml, "intermission1_long.txt", 2, 0, 10.4, 11000, 0x0F);
    ComparePacmanTuneWithTheOriginal(xml, "intermission1_long.txt", 2, 0x20, 10.4, 11000, 0x0F);
    ComparePacmanTuneWithTheOriginal(xml, "intermission2_long.txt", 2, 0x20, 8.3, 8000, 0x0F);
    ComparePacmanTuneWithTheOriginal(xml, "intermission3_long.txt", 2, 0x20, 8.0, 7500, 0x0F);
    // Both tunes put in the sound variables on the credit screen. Register 5 is the first voice's waveform, which copies an effect
    // variable once the tune is over.
    ComparePacmanTuneWithTheOriginal(xml, "poke01_long.txt", 1, 0, 11.4, 12000, 0x05);
    ComparePacmanTuneWithTheOriginal(xml, "poke02_long.txt", 2, 0, 10.4, 11000);  // the track's request ends after two passes of the tune (640 frames, 10.6 s); the poke stays
    // Tune 3 keeps the second and third voices silent; their waveform (0x0A, 0x0F) and frequency (0x16-0x19, 0x1B, 0x1C) registers copy
    // table bytes the original game's start-up leaves in its RAM, so they are not compared.
    constexpr std::uint32_t kSilentVoices = (1u << 0x0A) | (1u << 0x0F) | (0xFu << 0x16) | (3u << 0x1B);
    ComparePacmanTuneWithTheOriginal("nrallyx.xml", "rx_challenge_intro.txt", 3, 0, 6.0, 3640, -1, kSilentVoices);
    ComparePacmanTuneWithTheOriginal("nrallyx.xml", "rx_challenge.txt", 14, 0, 6.0, 1000, -1, kVoice0);
    ComparePacmanTuneWithTheOriginal("nrallyx.xml", "rx_start.txt", 4, 0, 3.8, 3000);
    ComparePacmanTuneWithTheOriginal("nrallyx.xml", "rx_round.txt", 1, 0, 6.0, 1000, -1, kVoice0);
}

// Tune 3 of New Rally-X (the challenging-stage jingle): its request does not set the game's table bytes 0x8B8C-0x8B91 and 0x8B98-0x8B99
// (the original game writes them only in its start-up memory test and its RAM clears). The audio is compared with and without them.
namespace {
std::string NrxXmlText(bool withTables) {
    const auto path = FindDefinitionXml("nrallyx.xml");
    if (!path) return {};
    std::ifstream in(*path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::string xml = text.str();
    if (withTables) {
        const std::string anchor = "<request command=\"3\">";
        const std::size_t at = xml.find(anchor);
        if (at == std::string::npos) return {};
        xml.insert(at + anchor.size(),
                   "<ram addr=\"0x8B8C\" value=\"0x9A\"/><ram addr=\"0x8B8D\" value=\"0xA9\"/><ram addr=\"0x8B8E\" value=\"0x01\"/>"
                   "<ram addr=\"0x8B8F\" value=\"0x10\"/><ram addr=\"0x8B90\" value=\"0x44\"/><ram addr=\"0x8B91\" value=\"0x44\"/>"
                   "<ram addr=\"0x8B98\" value=\"0x05\"/><ram addr=\"0x8B99\" value=\"0x07\"/>");
    }
    return xml;
}

std::unique_ptr<IMachine> BuildMachineFromXmlText(const std::string& xml) {
    const char* romRoot = RomRootOrNull();
    if (romRoot == nullptr || xml.empty()) return nullptr;
    const XmlParseResult parsed = ParseGameDefinition(xml);
    if (parsed.Status != XmlParseStatus::Ok) return nullptr;
    const ResourceResolver resolver{std::filesystem::path(romRoot)};
    const ResourceResolutionResult res = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (!res.Ok) return nullptr;
    ResourceResolutionResult resolved = res;
    const std::string driverXml = ExtractDriverElementXml(xml);
    if (!driverXml.empty()) resolved.Resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(driverXml.begin(), driverXml.end())));
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine), VariantId(parsed.Definition.Variant), resolved.Resources);
    if (machine) machine->Initialize();
    return machine;
}

// The audio (every voice weighted by its routing gain) of Tune 3, played after `before` had sounded for `beforeSeconds`.
std::vector<float> NrxTune3Audio(bool withTables, std::uint32_t before, double beforeSeconds, double seconds) {
    auto machine = BuildMachineFromXmlText(NrxXmlText(withTables));
    if (!machine) return {};
    LogicalChannelSink sink;
    if (before != 0) {
        SendRaw(*machine, before);
        RenderWeighted(*machine, sink, static_cast<std::uint64_t>(beforeSeconds * kBlocksPerSecond));
    }
    SendRaw(*machine, 3);
    return RenderWeighted(*machine, sink, static_cast<std::uint64_t>(seconds * kBlocksPerSecond));
}

}  // namespace

void NewRallyXTune3DoesNotDependOnWhatSoundedBefore() {
    std::printf("NewRallyXTune3DoesNotDependOnWhatSoundedBefore\n");
    if (BuildMachine("nrallyx.xml") == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set (or the ROM set was not found)\n");
        return;
    }
    const std::vector<float> alone = NrxTune3Audio(false, 0, 0.0, 6.0);
    // before: nothing, round tune, game-start tune, challenging-stage tune, round clear, game over, tune with the engine, credit, effects.
    for (std::uint32_t before : {0u, 1u, 4u, 14u, 11u, 2u, 15u, 13u, 5u, 6u, 12u}) {
        const std::vector<float> audio = NrxTune3Audio(false, before, 3.0, 6.0);
        const std::vector<float> audioWithTables = NrxTune3Audio(true, before, 3.0, 6.0);
        float peak = 0.0f;
        for (float x : audio) peak = std::max(peak, std::fabs(x));
        std::printf("  after request %u: peak %.4f, same as alone: %s, same as with the table bytes: %s\n", before, peak,
                    audio == alone ? "yes" : "NO", audio == audioWithTables ? "yes" : "NO");
        Check(peak > 0.01f, "Tune 3 is audible");
        Check(audio == alone, "Tune 3 sounds the same after any earlier request as on its own");
        Check(audio == audioWithTables, "Tune 3 sounds the same with and without the table bytes in its request");
    }
}
