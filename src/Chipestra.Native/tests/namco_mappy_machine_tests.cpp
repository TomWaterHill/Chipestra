// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "namco_mappy_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/mappy/namco_mappy_machine.h"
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
    std::uint32_t song;       // a long song of the game
    std::uint32_t otherSong;  // another sounding number
    std::uint8_t songNumber;  // the number the request writes (0: the default)
    double maxFirstSound;     // seconds from the request to the first sound (the sound program starts a song on its own beat)
};
const Game kGames[] = {{"mappyj.xml", 0x42, 0x4C, 0, 0.1}, {"grobda.xml", 0x42, 0x4D, 8, 0.2},
                       {"toypop.xml", 0x43, 0x45, 0, 0.2}, {"liblrabl.xml", 0x44, 0x4B, 0, 0.2}, {"gaplus.xml", 0x40, 0x44, 0, 0.2}};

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

void SendRaw(IMachine& machine, std::uint32_t value, std::uint8_t number = 0) {
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = value;
    cmd.Auxiliary = number;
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

void NamcoMappyMachinesAreRegistered() {
    std::printf("NamcoMappyMachinesAreRegistered\n");
    const char* ids[] = {"NAMCO_SUPERPAC", "NAMCO_MAPPY", "NAMCO_LIBLRABL", "NAMCO_GAPLUS"};
    for (const char* id : ids) {
        const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId(id));
        Check(def != nullptr, "catalog: the Mappy-family board is registered in the default MachineRegistry");
        if (def != nullptr) {
            Check(def->Category == MachineCategory::Arcade, "catalog: the board is an arcade board");
            Check(def->Manufacturer == "Namco", "catalog: the board's manufacturer is Namco");
            const std::size_t variants = def->Id == MachineId("NAMCO_LIBLRABL") ? 2u : 1u;  // Libble Rabble and Toypop
            Check(def->Variants.size() == variants, "catalog: the board has its variants");
        }
    }
}

void NamcoMappyRealRomRequestsSoundAtOnce() {
    std::printf("NamcoMappyRealRomRequestsSoundAtOnce\n");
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
        SendRaw(*m, game.song, game.songNumber);
        double first = -1.0;
        RenderWeighted(*m, sink, 2 * kBlocksPerSecond, &first);
        std::printf("  %s: first sound at %.3f s\n", game.xml, first);
        Check(first >= 0.0 && first <= game.maxFirstSound, "a request sounds at once (at most 0.1 s, 0.2 s for a song that starts on the sound program's own beat)");
        Check(m->LogicalChannels().size() == 8, "the 15XX has eight voices");
    }
}

void NamcoMappyRealRomSwitchingRequestsMatchesAFreshMachine() {
    std::printf("NamcoMappyRealRomSwitchingRequestsMatchesAFreshMachine\n");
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
        SendRaw(*m, game.song, game.songNumber);
        RenderWeighted(*m, sink, 2 * kBlocksPerSecond);
        SendRaw(*m, game.otherSong);
        const std::vector<float> switched = RenderWeighted(*m, sink, 3 * kBlocksPerSecond);
        Check(alone == switched, "a request after another request is bit-identical to the request on a fresh machine");
    }
}

namespace {

// One recorded request: the record file, the shared-RAM offset the main CPU writes the request to, the number written there, and
// the Auxiliary byte Chipestra's request carries (0x20 keeps writing the number at every frame).
struct RecordedRequest {
    std::string file;
    unsigned slot;
    unsigned value;
    std::uint8_t auxiliary;
    double seconds;  // how long the comparison renders
};

// Plays recorded requests of a game (recorded in MAME, one cold start per request, see
// <CHIPESTRA_REFERENCE_DIR>/<folder>/real_game) and compares the sound CPU's writes into the 15XX with the recorded ones.
// alignToFirstSound: the sound CPU of the original was already in the middle of its register update when the request came, so the
// comparison starts at the first write with a nonzero value on both sides, and the first update after that (up to 64 writes), which
// may hold the previous state of the original on one side, is not compared.
void CompareRequestsWithTheOriginal(const char* xml, const char* folder, unsigned sharedRamAddress, const std::vector<RecordedRequest>& requests,
                                    bool alignToFirstSound = false) {
    if (RomRootOrNull() == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const char* referenceDir = nullptr;
#if defined(_MSC_VER)
    static std::string referenceText;
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, "CHIPESTRA_REFERENCE_DIR") == 0 && buffer != nullptr) {
        referenceText = buffer;
        std::free(buffer);
        if (!referenceText.empty()) referenceDir = referenceText.c_str();
    }
#else
    referenceDir = std::getenv("CHIPESTRA_REFERENCE_DIR");
#endif
    if (referenceDir == nullptr || referenceDir[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - %s is not compared with the real game's\n", xml);
        return;
    }
    struct Write { std::uint16_t offset; std::uint8_t value; double time; };
    for (const RecordedRequest& request : requests) {
        std::ifstream log(ReferenceFolder(folder, "", "real_game") / request.file);
        Check(log.good(), "reference record exists in <folder>/real_game");
        if (!log.good()) continue;
        auto machine = BuildMachine(xml);
        if (!machine) {
            std::printf("  SKIP: %s (ROM set not found)\n", xml);
            return;
        }
        auto* m = dynamic_cast<NamcoMappyMachine*>(machine.get());
        Check(m != nullptr, "the machine is a Mappy-family machine");
        if (m == nullptr) return;
        std::vector<Write> original;
        double requestTime = -1.0;
        std::string line;
        while (std::getline(log, line)) {
            char kind = 0; double t = 0; unsigned frame = 0, addr = 0, value = 0;
            if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &addr, &value) != 5) continue;
            if (kind == 'A' && frame > 650 && addr == sharedRamAddress + request.slot && value == request.value && requestTime < 0.0) requestTime = t;
            else if (kind == 'S' && requestTime >= 0.0) original.push_back({static_cast<std::uint16_t>(addr), static_cast<std::uint8_t>(value), t});
        }
        Check(requestTime > 0.0 && !original.empty(), "the record holds the request and the sound CPU's writes");
        if (requestTime < 0.0 || original.empty()) continue;
        std::vector<Write> ours;
        m->SetRegisterWriteObserverForTest([&](std::uint16_t offset, std::uint8_t value) { ours.push_back({offset, value, m->CpuSecondsForTest()}); });
        SendRaw(*machine, request.slot, request.auxiliary);
        LogicalChannelSink sink;
        for (std::uint64_t tick = 0; tick < static_cast<std::uint64_t>(request.seconds * 192000); tick += Mixer::kBlockSizeFrames) {
            sink.ClearAll();
            machine->Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
        }
        if (alignToFirstSound) {
            auto dropSilentStart = [](std::vector<Write>& writes) {
                std::size_t first = 0;
                while (first < writes.size() && writes[first].value == 0) ++first;
                writes.erase(writes.begin(), writes.begin() + static_cast<std::ptrdiff_t>(first));
            };
            dropSilentStart(original);
            dropSilentStart(ours);
        }
        if (alignToFirstSound) {
            const std::size_t skip = std::min<std::size_t>(64, std::min(original.size(), ours.size()));
            original.erase(original.begin(), original.begin() + static_cast<std::ptrdiff_t>(skip));
            ours.erase(ours.begin(), ours.begin() + static_cast<std::ptrdiff_t>(skip));
        }
        const std::size_t n = std::min(original.size(), ours.size());
        std::size_t same = 0;
        std::size_t firstDifference = static_cast<std::size_t>(-1);
        std::size_t lateDifference = static_cast<std::size_t>(-1);
        double worstTimeDifference = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            if (original[i].offset == ours[i].offset && original[i].value == ours[i].value) {
                ++same;
                worstTimeDifference = std::max(worstTimeDifference, std::fabs((original[i].time - original[0].time) - (ours[i].time - ours[0].time)));
            }
            else if (firstDifference == static_cast<std::size_t>(-1)) firstDifference = i;
            else if (i >= 256 && lateDifference == static_cast<std::size_t>(-1)) lateDifference = i;
        }
        std::printf("  %s: %zu of %zu writes identical (original %zu, ours %zu)\n", request.file.c_str(), same, n, original.size(), ours.size());
        if (lateDifference != static_cast<std::size_t>(-1)) {
            std::printf("    first difference after the first 256 writes: write %zu at %.4f s: original reg %02X = %02X, ours reg %02X = %02X\n", lateDifference,
                        original[lateDifference].time - original[0].time, original[lateDifference].offset, original[lateDifference].value, ours[lateDifference].offset,
                        ours[lateDifference].value);
        }
        if (firstDifference != static_cast<std::size_t>(-1)) {
            std::printf("    first difference at write %zu: original reg %02X = %02X, ours reg %02X = %02X\n", firstDifference, original[firstDifference].offset,
                        original[firstDifference].value, ours[firstDifference].offset, ours[firstDifference].value);
        }
        std::printf("    largest time difference %.4f s\n", worstTimeDifference);
        Check(worstTimeDifference < 0.002, "the writes come at the same times as in the original (within 2 ms)");
        Check(same == n, "every write of the sound CPU into the 15XX (register and value, in order) matches the original game");
    }
}

}  // namespace

// Toypop's sound test: numbers 0x00-0x1B (the others are silent); number n is the request slot 0x40 + n.
void NamcoMappyToypopMatchesTheOriginalSoundTest() {
    std::printf("NamcoMappyToypopMatchesTheOriginalSoundTest\n");
    std::vector<RecordedRequest> requests;
    for (unsigned n = 0; n <= 0x1B; ++n) {
        char name[32];
        std::snprintf(name, sizeof name, "raw_%02X.txt", n);
        requests.push_back({name, 0x40u + n, 1, 0, 12.0});
    }
    // The game writes numbers 0x43 (name entry) and 0x44 (main tune) again at every frame while they play.
    requests.push_back({"hold_44.txt", 0x44, 1, 0x20, 70.0});
    requests.push_back({"hold_43.txt", 0x43, 1, 0x20, 70.0});
    CompareRequestsWithTheOriginal("toypop.xml", "namco_toypop", 0x6800, requests);
}

// Libble Rabble's sound test: numbers 0x01-0x13 are the request slots 0x41-0x53, number 0x14 is the slot 0xE0. The last record is the
// stage song as the game requests it (the slot written again at every frame).
void NamcoMappyLibbleRabbleMatchesTheOriginalSoundTest() {
    std::printf("NamcoMappyLibbleRabbleMatchesTheOriginalSoundTest\n");
    std::vector<RecordedRequest> requests;
    for (unsigned n = 1; n <= 0x14; ++n) {
        char name[32];
        std::snprintf(name, sizeof name, "raw_%02X.txt", n);
        requests.push_back({name, n == 0x14 ? 0xE0u : 0x40u + n, 1, 0, 12.0});
    }
    for (unsigned number = 1; number <= 7; ++number) {
        char name[32];
        std::snprintf(name, sizeof name, "game_40_%u.txt", number);
        requests.push_back({name, 0x40, number, static_cast<std::uint8_t>(number), 12.0});
    }
    requests.push_back({"hold_44.txt", 0x44, 1, 0x20, 70.0});
    requests.push_back({"game_46_4.txt", 0x46, 4, 4, 12.0});
    requests.push_back({"game_46_6.txt", 0x46, 6, 6, 12.0});
    requests.push_back({"game_46_8.txt", 0x46, 8, 8, 12.0});
    requests.push_back({"game_47_4.txt", 0x47, 4, 4, 12.0});
    CompareRequestsWithTheOriginal("liblrabl.xml", "namco_liblrabl", 0x6000, requests);
}

static void CompareTheSoundTest(const char* xml, const char* folder, unsigned base, unsigned count, const std::vector<unsigned>& values,
                                bool alignToFirstSound = false, std::uint8_t extraAuxiliary = 0, unsigned skippedNumber = ~0u) {
    std::vector<RecordedRequest> requests;
    for (unsigned number = 0; number < count; ++number) {
        if (number == skippedNumber) continue;
        char name[32];
        std::snprintf(name, sizeof name, "raw_%02X.txt", number);
        const unsigned value = number < values.size() ? values[number] : 1u;
        requests.push_back({name, 0x40u + number, value, static_cast<std::uint8_t>(value | extraAuxiliary), 12.0});
    }
    CompareRequestsWithTheOriginal(xml, folder, base, requests, alignToFirstSound);
}

void NamcoMappyMappyMatchesTheOriginalSoundTest() {
    std::printf("NamcoMappyMappyMatchesTheOriginalSoundTest\n");
    CompareTheSoundTest("mappyj.xml", "namco_mappy", 0x4000, 0x17, {});
    // The game writes number 0x42 again at every frame while its tune plays.
    CompareRequestsWithTheOriginal("mappyj.xml", "namco_mappy", 0x4000, {{"hold_42.txt", 0x42, 1, 0x20, 70.0}});
}

void NamcoMappyTowerOfDruagaMatchesTheOriginalSoundTest() {
    std::printf("NamcoMappyTowerOfDruagaMatchesTheOriginalSoundTest\n");
    CompareTheSoundTest("todruaga.xml", "namco_todruaga", 0x4000, 0x20, {});
    // The game writes number 0x45 again at every frame while its tune plays.
    CompareRequestsWithTheOriginal("todruaga.xml", "namco_todruaga", 0x4000, {{"hold_45.txt", 0x45, 1, 0x20, 70.0}});
}

void NamcoMappyGrobdaMatchesTheOriginalSoundTest() {
    std::printf("NamcoMappyGrobdaMatchesTheOriginalSoundTest\n");
    CompareTheSoundTest("grobda.xml", "namco_grobda", 0x4000, 0x10, {1, 1, 8}, false, 0, 0x0C);
    // Number 0x0C also writes 1 to slot 0x7F (the track's request address, Auxiliary bit 0x10).
    CompareRequestsWithTheOriginal("grobda.xml", "namco_grobda", 0x4000, {{"raw_0C.txt", 0x4C, 1, 0x11, 12.0}});
    // Number 0x4A held at every frame (the name entry keeps the slot non-zero): the tune goes on past its first pass.
    CompareRequestsWithTheOriginal("grobda.xml", "namco_grobda", 0x4000, {{"hold_4A.txt", 0x4A, 1, 0x20, 70.0}});
}

void NamcoMappyGaplusMatchesTheOriginalSoundTest() {
    std::printf("NamcoMappyGaplusMatchesTheOriginalSoundTest\n");
    // Number 0x10 is not compared: the original still holds the frequency of an unused voice from before the test (its volume is 0).
    CompareTheSoundTest("gaplus.xml", "namco_gaplus", 0x6000, 0x1A, {}, true, 0, 0x10);
    // The game writes number 0x49 again at every frame while its sound plays.
    CompareRequestsWithTheOriginal("gaplus.xml", "namco_gaplus", 0x6000, {{"hold_49.txt", 0x49, 1, 0x20, 70.0}, {"hold_43.txt", 0x43, 1, 0x20, 70.0}}, true);
}

namespace {

std::unique_ptr<IMachine> BuildMachineAndTracks(const char* xmlName, std::vector<TrackDefinition>* tracks) {
    const auto path = FindDefinitionXml(xmlName);
    if (!path) return nullptr;
    std::ifstream in(*path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    if (parsed.Status != XmlParseStatus::Ok) return nullptr;
    *tracks = parsed.Definition.Tracks;
    return BuildMachine(xmlName);
}

float PeakOf(const std::vector<float>& samples, std::size_t from) {
    float peak = 0.0f;
    for (std::size_t i = from; i < samples.size(); ++i) peak = std::max(peak, std::fabs(samples[i]));
    return peak;
}

}  // namespace

// Every Namco board with a request-driven sound program: the Music Stop (a control track) silences the board and the next
// request plays again.
void NamcoMusicStopSilencesTheBoardAndTheNextTunePlays() {
    std::printf("NamcoMusicStopSilencesTheBoardAndTheNextTunePlays\n");
    if (RomRootOrNull() == nullptr) {
        std::printf("SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const char* xmls[] = {"puckman.xml", "polepos.xml", "xevious.xml", "mappyj.xml", "pacland.xml"};
    for (const char* xml : xmls) {
        std::vector<TrackDefinition> tracks;
        auto machine = BuildMachineAndTracks(xml, &tracks);
        Check(machine != nullptr, "music stop: the game's machine is built");
        if (!machine) continue;
        const TrackDefinition* stop = nullptr;
        const TrackDefinition* song = nullptr;
        for (const TrackDefinition& t : tracks) {
            if (t.IsControlCommand && stop == nullptr) stop = &t;
            if (!t.IsControlCommand && song == nullptr) song = &t;
        }
        Check(stop != nullptr && song != nullptr, "music stop: the game has a control track and a song");
        if (stop == nullptr || song == nullptr) continue;
        const auto send = [&](const TrackDefinition& t) {
            MusicCommand cmd;
            cmd.Kind = MusicCommandKind::Raw;
            cmd.Value = static_cast<std::uint32_t>(std::stoul(t.Command, nullptr, 0));
            cmd.Auxiliary = t.Auxiliary;
            machine->SendCommand(cmd);
        };
        MusicCommand stopCommand;
        stopCommand.Kind = MusicCommandKind::Raw;
        stopCommand.Auxiliary = stop->Auxiliary;
        Check(machine->AcceptsCommand(stopCommand), "music stop: the control track is accepted");
        LogicalChannelSink sink;
        send(*song);
        const std::vector<float> first = RenderWeighted(*machine, sink, 3 * kBlocksPerSecond);
        Check(PeakOf(first, 0) > 0.001f, "music stop: the song sounds before the stop");
        send(*stop);
        const std::vector<float> stopped = RenderWeighted(*machine, sink, 2 * kBlocksPerSecond);
        Check(PeakOf(stopped, stopped.size() / 4) < 0.0005f, "music stop: nothing sounds after the stop");
        send(*song);
        const std::vector<float> again = RenderWeighted(*machine, sink, 3 * kBlocksPerSecond);
        Check(PeakOf(again, 0) > 0.001f, "music stop: the next song sounds after the stop");
    }
}

void NamcoRequestHoldEndsARepeatingTune() {
    std::printf("NamcoRequestHoldEndsARepeatingTune\n");
    if (RomRootOrNull() == nullptr) {
        std::printf("SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    // Pac-Man's coffee-break tune is repeated by the sound routine for as long as its request stays set; the request
    // (hold_frames 640) ends after two passes of the tune (640 frames), the tune stops and the board falls silent.
    std::vector<TrackDefinition> tracks;
    auto machine = BuildMachineAndTracks("puckman.xml", &tracks);
    Check(machine != nullptr, "request hold: the game's machine is built");
    if (!machine) return;
    const TrackDefinition* song = nullptr;
    for (const TrackDefinition& t : tracks) {
        if (t.Id == "M02") song = &t;
    }
    Check(song != nullptr && !song->Loops, "request hold: Music 2 is a track that ends by itself");
    if (song == nullptr) return;
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint32_t>(std::stoul(song->Command, nullptr, 0));
    cmd.Auxiliary = song->Auxiliary;
    machine->SendCommand(cmd);
    LogicalChannelSink sink;
    const std::vector<float> playing = RenderWeighted(*machine, sink, 4 * kBlocksPerSecond);
    Check(PeakOf(playing, 0) > 0.001f, "request hold: the tune sounds while the request is held");
    RenderWeighted(*machine, sink, 8 * kBlocksPerSecond);
    const std::vector<float> after = RenderWeighted(*machine, sink, 5 * kBlocksPerSecond);
    Check(PeakOf(after, 0) < 0.0005f, "request hold: the board is silent 12 s after the request, and stays so for 5 s");
}
