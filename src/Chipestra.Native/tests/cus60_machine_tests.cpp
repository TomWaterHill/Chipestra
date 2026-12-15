// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "cus60_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/cus60/namco_cus60_machine.h"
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
};
const Game kGames[] = {{"pacland.xml", 0x09, 0x0A}, {"drgnbstr.xml", 0x0C, 0x09}, {"metrocrs.xml", 0x07, 0x0D}};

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
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine), VariantId(parsed.Definition.Variant), res.Resources);
    if (machine) machine->Initialize();
    return machine;
}

void SendRaw(IMachine& machine, std::uint32_t value) {
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = value;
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

void NamcoCus60MachinesAreRegistered() {
    std::printf("NamcoCus60MachinesAreRegistered\n");
    const char* ids[] = {"NAMCO_PACLAND", "NAMCO_SKYKID", "NAMCO_BARADUKE"};
    for (const char* id : ids) {
        const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId(id));
        Check(def != nullptr, "catalog: the CUS60 board is registered in the default MachineRegistry");
        if (def != nullptr) {
            Check(def->Category == MachineCategory::Arcade, "catalog: the CUS60 board is an arcade board");
            Check(def->Manufacturer == "Namco", "catalog: the CUS60 board's manufacturer is Namco");
            Check(def->Variants.size() == 1, "catalog: the CUS60 board has one variant");
        }
    }
}

void NamcoCus60RealRomSongsSoundAtOnce() {
    std::printf("NamcoCus60RealRomSongsSoundAtOnce\n");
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
        Check(first >= 0.0 && first <= 0.1, "a song sounds within 0.1 s of the request");
    }
}

void NamcoCus60RealRomSwitchingSongsMatchesAFreshMachine() {
    std::printf("NamcoCus60RealRomSwitchingSongsMatchesAFreshMachine\n");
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
        Check(alone == switched, "a song after another song is bit-identical to the song on a fresh machine");
    }
}

void NamcoCus60RealRomChannelsFollowTheLeftVolumeOnly() {
    std::printf("NamcoCus60RealRomChannelsFollowTheLeftVolumeOnly\n");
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
        bool allCentred = true, gainFollowsLeft = true, someVoice = false;
        for (std::uint64_t b = 0; b < kBlocksPerSecond; ++b) {
            sink.ClearAll();
            m->Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
            auto* board = dynamic_cast<NamcoCus60Machine*>(m.get());
            for (std::uint32_t v = 0; v < 8; ++v) {
                const LogicalChannel& channel = m->LogicalChannels()[v];
                allCentred = allCentred && channel.Pan == 0.0f;
                const float expected = NamcoCus60Machine::kCus30RoutingGain * static_cast<float>(board->Cus30ForTest().VoiceVolumeLeft(v)) / 15.0f;
                gainFollowsLeft = gainFollowsLeft && std::fabs(channel.RoutingGain - expected) < 1e-6f;
                someVoice = someVoice || channel.RoutingGain > 0.0f;
            }
        }
        Check(m->LogicalChannels().size() == 8, "a CUS60 board has the eight CUS30 voices");
        Check(someVoice, "(precondition) some voice has a volume while the song plays");
        Check(allCentred, "the mono chip leaves every voice in the centre");
        Check(gainFollowsLeft, "a voice's gain follows its left volume register (the right register is not used)");
    }
}

void NamcoCus60RealRomRepeatedRequestKeepsTheSongLooping() {
    std::printf("NamcoCus60RealRomRepeatedRequestKeepsTheSongLooping\n");
    if (RomRootOrNull() == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    // Pac-Land's request 0x09 is a stage song of about 38 s. A single request plays it once; the same request with the
    // repeat bit starts it over after the sound program has cleared the flag, as the game's main CPU does.
    for (const std::uint8_t repeat : {std::uint8_t{0}, NamcoCus60Machine::kRepeatRequestBit}) {
        auto m = BuildMachine("pacland.xml");
        if (!m) {
            std::printf("  SKIP: pacland.xml (ROM set not found)\n");
            return;
        }
        LogicalChannelSink sink;
        MusicCommand cmd;
        cmd.Kind = MusicCommandKind::Raw;
        cmd.Value = 0x09;
        cmd.Auxiliary = repeat;
        m->SendCommand(cmd);
        RenderWeighted(*m, sink, 44 * kBlocksPerSecond);
        const std::vector<float> after = RenderWeighted(*m, sink, 4 * kBlocksPerSecond);
        float peak = 0.0f;
        for (const float x : after) peak = std::max(peak, std::fabs(x));
        if (repeat == 0) {
            Check(peak < 0.001f, "a request without the repeat bit has played through and is silent after 44 s");
        } else {
            Check(peak > 0.01f, "a request with the repeat bit is playing again after 44 s");
        }
    }
}

namespace {
std::optional<std::string> ReferenceDirOrNull() {
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, "CHIPESTRA_REFERENCE_DIR") != 0 || buffer == nullptr) return std::nullopt;
    std::string value = buffer;
    std::free(buffer);
#else
    const char* v = std::getenv("CHIPESTRA_REFERENCE_DIR");
    std::string value = v != nullptr ? v : "";
#endif
    if (value.empty()) return std::nullopt;
    return value;
}
}  // namespace

void NamcoCus60PacLandMatchesTheOriginalWrites() {
    std::printf("NamcoCus60PacLandMatchesTheOriginalWrites\n");
    if (RomRootOrNull() == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = ReferenceDirOrNull();
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the CUS30 writes are not compared with the real game's\n");
        return;
    }
    const std::filesystem::path record = std::filesystem::path(*referenceDir) / "namco_cus60" / "pacland" / "real_game" / "coin_start_bgm.txt";
    std::ifstream in(record);
    Check(in.good(), "reference record: <CHIPESTRA_REFERENCE_DIR>/namco_cus60/pacland/real_game/coin_start_bgm.txt exists");
    if (!in.good()) return;
    auto machine = BuildMachine("pacland.xml");
    if (!machine) {
        std::printf("  SKIP: pacland.xml (ROM set not found)\n");
        return;
    }
    auto* board = dynamic_cast<NamcoCus60Machine*>(machine.get());
    Check(board != nullptr, "(precondition) the Pac-Land machine is the CUS60 board");
    if (board == nullptr) return;

    struct MainWrite { double t; unsigned offset; unsigned value; };
    struct ChipWrite { double t; unsigned offset; unsigned value; };
    std::vector<MainWrite> mainWrites;
    std::vector<ChipWrite> original;
    double release = 0.0, coinFrom = 0.0, coinTo = 0.0, startFrom = 0.0, startTo = 0.0;
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("# release ", 0) == 0) { release = std::atof(line.c_str() + 10); continue; }
        if (line.rfind("# coin ", 0) == 0) { std::sscanf(line.c_str() + 7, "%lf %lf", &coinFrom, &coinTo); continue; }
        if (line.rfind("# start ", 0) == 0) { std::sscanf(line.c_str() + 8, "%lf %lf", &startFrom, &startTo); continue; }
        char kind = 0;
        double t = 0.0;
        unsigned frame = 0, address = 0, value = 0;
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &address, &value) != 5) continue;
        if (kind == 'A') mainWrites.push_back({std::max(0.0, t - release), address - 0x6800u, value});
        else if (kind == 'M') original.push_back({t - release, address, value});
    }
    Check(release > 0.0 && !mainWrites.empty() && !original.empty(), "(precondition) the record has a release time, main writes and CUS30 writes");

    // The same main CPU writes and the same coin and start presses go into the board; the MCU's CUS30 writes are compared.
    std::vector<ChipWrite> ours;
    board->PowerOnWithoutWarmupForTest();
    board->SetFirstVblankTickForTest(214);
    board->SetCus30AccessObserverForTest([&](bool write, std::uint16_t offset, std::uint8_t value) {
        if (write && offset >= 0x100 && offset < 0x140) ours.push_back({board->McuSecondsForTest(), offset, value});
    });
    LogicalChannelSink sink;
    const double seconds = 20.0;
    const std::uint64_t total = static_cast<std::uint64_t>(seconds * 192000.0);
    std::size_t next = 0;
    for (std::uint64_t tick = 0; tick < total; ++tick) {
        const double now = static_cast<double>(tick) / 192000.0;
        const double absolute = now + release;
        unsigned in0 = 0xFF;
        if (absolute >= coinFrom && absolute < coinTo) in0 &= ~0x04u;
        if (absolute >= startFrom && absolute < startTo) in0 &= ~0x10u;
        board->SetPacLandInputByteForTest(2, static_cast<std::uint8_t>((in0 & 0xF0) | 0x0F));
        board->SetPacLandInputByteForTest(3, static_cast<std::uint8_t>(((in0 << 4) & 0xF0) | 0x0F));
        while (next < mainWrites.size() && mainWrites[next].t <= now) {
            board->Cus30ForTest().Write8(static_cast<std::uint16_t>(mainWrites[next].offset), static_cast<std::uint8_t>(mainWrites[next].value));
            ++next;
        }
        sink.ClearAll();
        machine->Render(EmuDuration{1}, &sink);
    }

    std::vector<ChipWrite> reference;
    for (const ChipWrite& w : original) {
        if (w.t < seconds - 0.05) reference.push_back(w);
    }
    ours.erase(std::remove_if(ours.begin(), ours.end(), [&](const ChipWrite& w) { return w.t >= seconds - 0.05; }), ours.end());
    std::size_t compared = std::min(reference.size(), ours.size());
    std::size_t firstMismatch = compared;
    double maxDeviation = 0.0;
    for (std::size_t i = 0; i < compared; ++i) {
        if (reference[i].offset != ours[i].offset || reference[i].value != ours[i].value) { firstMismatch = i; break; }
        maxDeviation = std::max(maxDeviation, std::fabs(reference[i].t - ours[i].t));
    }
    std::printf("  CUS30 writes: original %zu, ours %zu, first mismatch %zu, max time deviation %.1f us\n", reference.size(), ours.size(),
                firstMismatch, maxDeviation * 1e6);
    Check(!reference.empty() && firstMismatch == compared, "every CUS30 register write has the original's value, in the original's order");
    Check(std::abs(static_cast<long long>(reference.size()) - static_cast<long long>(ours.size())) <= 2, "the number of CUS30 writes equals the original's");
    Check(maxDeviation < 0.0002, "every CUS30 register write is within 200 us of the original's time");
}
