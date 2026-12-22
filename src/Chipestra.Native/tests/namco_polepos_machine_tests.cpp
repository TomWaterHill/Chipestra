// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "namco_polepos_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/cpu/mb88xx/mame_derived_mb88xx_adapter.h"
#include "devices/namco/polepos/namco_polepos_machine.h"
#include "devices/nintendo/nes/nes_driver_config.h"
#include "machine_registry.h"
#include "mixer.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "xml_definition_parser.h"

#include "chipestra_abi.h"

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

std::unique_ptr<IMachine> BuildMachine(const char* xmlName) {
    const auto romRoot = EnvOrNull("CHIPESTRA_ROM_ROOT");
    if (!romRoot) return nullptr;
    const auto path = FindDefinitionXml(xmlName);
    if (!path) return nullptr;
    std::ifstream in(*path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    if (parsed.Status != XmlParseStatus::Ok) return nullptr;
    const ResourceResolver resolver{std::filesystem::path(*romRoot)};
    ResourceResolutionResult res = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (!res.Ok) return nullptr;
    const std::string driverXml = ExtractDriverElementXml(text.str());
    if (!driverXml.empty()) res.Resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(driverXml.begin(), driverXml.end())));
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine), VariantId(parsed.Definition.Variant), res.Resources);
    if (machine) machine->Initialize();
    return machine;
}

void SendRaw(IMachine& machine, std::uint32_t value) {
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = static_cast<std::uint8_t>(value);
    machine.SendCommand(cmd);
}

constexpr std::uint64_t kBlocksPerSecond = 192000 / Mixer::kBlockSizeFrames;

// Renders `blocks` blocks and returns every channel's samples weighted by the channel's routing gain at that block.
std::vector<float> RenderWeighted(IMachine& machine, LogicalChannelSink& sink, std::uint64_t blocks, double* firstAudibleSeconds = nullptr) {
    std::vector<float> out;
    for (std::uint64_t b = 0; b < blocks; ++b) {
        sink.ClearAll();
        machine.Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
        float peak = 0.0f;
        for (const LogicalChannel& channel : machine.LogicalChannels()) {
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

struct Game {
    const char* xml;
};
const Game kGames[] = {{"polepos.xml"}, {"polepos2.xml"}};
// Requests of each kind: a waveform-generator effect, the 54XX one-shot, a continuous 54XX sound, a voice, an engine.
constexpr std::uint32_t kWsgEffect = 1;
constexpr std::uint32_t kOneShot = 17;
constexpr std::uint32_t kContinuous = 20;
constexpr std::uint32_t kVoice = 33;
constexpr std::uint32_t kEngine = 36;

}  // namespace

void NamcoPoleposMb88xxExecutesTheBasicInstructions() {
    std::printf("NamcoPoleposMb88xxExecutesTheBasicInstructions\n");
    MameDerivedMb88xxAdapter cpu;
    // LI #5; AI #3; TAY; AI #15 (carry out); NOP
    cpu.SetProgram({0x95, 0x73, 0x04, 0x7F, 0x00});
    cpu.Reset();
    cpu.Execute(1);
    Check(cpu.GetSnapshot().a == 5, "LI loads the accumulator");
    cpu.Execute(1);
    Check(cpu.GetSnapshot().a == 8, "AI adds an immediate");
    cpu.Execute(1);
    Check(cpu.GetSnapshot().y == 8, "TAY copies the accumulator into Y");
    cpu.Execute(1);
    const auto snap = cpu.GetSnapshot();
    Check(snap.a == 7 && snap.cf == 1, "AI wraps to four bits and sets the carry");
    Check(cpu.Pc() == 4, "the program counter follows the instructions");
}

void NamcoPoleposMb88xxTakesTheExternalInterruptOnTheRisingEdge() {
    std::printf("NamcoPoleposMb88xxTakesTheExternalInterruptOnTheRisingEdge\n");
    MameDerivedMb88xxAdapter cpu;
    std::vector<std::uint8_t> program(64, 0x00);
    // 0x00: JPL 0x08 (the reset entry skips the vector area); 0x02: LI #9; 0x03: RTI; 0x08: EN 0x04, then NOPs
    program[0x00] = 0x68;
    program[0x01] = 0x08;
    program[0x02] = 0x99;
    program[0x03] = 0x3C;
    program[0x08] = 0x3E;
    program[0x09] = 0x04;
    cpu.SetProgram(program);
    cpu.Reset();
    cpu.Execute(1);  // JPL
    cpu.Execute(1);  // EN 0x04
    cpu.SetIrqLine(true);
    for (int i = 0; i < 6 && cpu.GetSnapshot().a != 9; ++i) cpu.Execute(1);
    Check(cpu.GetSnapshot().a == 9, "a rising edge on the interrupt pin runs the handler at address 2");
    // The line stays high: no second interrupt after the return.
    for (int i = 0; i < 6; ++i) cpu.Execute(1);
    Check(cpu.Pc() >= 0x0A, "the handler returned to the interrupted code");
    cpu.SetIrqLine(false);
    cpu.SetIrqLine(true);
    bool again = false;
    for (int i = 0; i < 6; ++i) {
        cpu.Execute(1);
        if (cpu.Pc() == 3) again = true;
    }
    Check(again, "a second rising edge enters the handler again");
}

void NamcoPoleposMachinesAreRegistered() {
    std::printf("NamcoPoleposMachinesAreRegistered\n");
    const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId("NAMCO_POLEPOS"));
    Check(def != nullptr, "catalog: the board is registered in the default MachineRegistry");
    if (def != nullptr) {
        Check(def->Category == MachineCategory::Arcade, "catalog: the board is an arcade board");
        Check(def->Manufacturer == "Namco", "catalog: the board's manufacturer is Namco");
    }
}

void NamcoPoleposRealRomRequestsSoundAtOnce() {
    std::printf("NamcoPoleposRealRomRequestsSoundAtOnce\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    for (const Game& game : kGames) {
        for (const std::uint32_t request : {kWsgEffect, kOneShot, kContinuous, kVoice, kEngine}) {
            auto m = BuildMachine(game.xml);
            if (!m) {
                std::printf("  SKIP: %s (ROM set not found)\n", game.xml);
                break;
            }
            LogicalChannelSink sink;
            SendRaw(*m, request);
            double first = -1.0;
            RenderWeighted(*m, sink, 2 * kBlocksPerSecond, &first);
            std::printf("  %s request %u: first sound at %.3f s\n", game.xml, request, first);
            Check(first >= 0.0 && first <= 0.1, "a request sounds within 0.1 s");
            Check(m->LogicalChannels().size() == 13, "eight waveform voices, the engine, three 54XX stages and the 52XX");
        }
    }
}

void NamcoPoleposRealRomSwitchingRequestsMatchesAFreshMachine() {
    std::printf("NamcoPoleposRealRomSwitchingRequestsMatchesAFreshMachine\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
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
        SendRaw(*fresh, kVoice);
        const std::vector<float> alone = RenderWeighted(*fresh, freshSink, 2 * kBlocksPerSecond);
        auto m = BuildMachine(game.xml);
        LogicalChannelSink sink;
        SendRaw(*m, kOneShot);
        RenderWeighted(*m, sink, kBlocksPerSecond);
        SendRaw(*m, kVoice);
        const std::vector<float> switched = RenderWeighted(*m, sink, 2 * kBlocksPerSecond);
        std::size_t at = 0;
        while (at < alone.size() && at < switched.size() && alone[at] == switched[at]) ++at;
        std::printf("  %s: first difference at sample %zu of %zu (%.3f s)\n", game.xml, at, alone.size(), static_cast<double>(at) / (13.0 * 192000.0));
        Check(alone == switched, "a request after another request is bit-identical to the request on a fresh machine");
    }
}

namespace {
struct WriteEvent {
    char kind;  // 'A' waveform-generator register, 'B' 06XX window, 'E' engine latch
    double t;
    std::uint16_t address;
    std::uint8_t value;
};

// The original's writes (file <id>_ab.txt: waveform registers 0x83C0-0x83FF and the 06XX window 0x9000-0x91FF; file <id>_e.txt:
// the engine latches 0xA200-0xA3FF) after the request was written into its memory (the line starting with P).
std::vector<WriteEvent> ReadOriginal(const std::filesystem::path& dir, const std::string& id) {
    std::vector<WriteEvent> events;
    for (const char* suffix : {"_ab.txt", "_e.txt"}) {
        std::ifstream in(dir / (id + suffix));
        std::string line;
        double pokeTime = -1.0;
        while (std::getline(in, line)) {
            char kind = 0;
            double t = 0;
            int frame = 0;
            unsigned address = 0, value = 0;
            if (line.size() > 2 && line[0] == 'P') {
                std::sscanf(line.c_str(), "P %lf", &t);
                if (pokeTime < 0.0) pokeTime = t;
                continue;
            }
            if (std::sscanf(line.c_str(), "%c %lf %d %x %x", &kind, &t, &frame, &address, &value) != 5) continue;
            if (pokeTime < 0.0 || t < pokeTime) continue;
            const bool engine = kind == 'A' && address >= 0xA000;
            events.push_back({engine ? 'E' : kind, t, static_cast<std::uint16_t>(engine ? (address & 0xA300) : address), static_cast<std::uint8_t>(value)});
        }
    }
    std::stable_sort(events.begin(), events.end(), [](const WriteEvent& a, const WriteEvent& b) { return a.t < b.t; });
    return events;
}
}  // namespace

void NamcoPoleposRealRomMatchesTheOriginalWrites() {
    std::printf("NamcoPoleposRealRomMatchesTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the real game's\n");
        return;
    }
    const std::filesystem::path dir = ReferenceFolder("namco_polepos", "", "real_game");
    struct Case {
        const char* id;
        std::uint32_t request;
    };
    const Case cases[] = {{"w00", kWsgEffect}, {"n1", kOneShot}, {"v1", kVoice}};
    for (const Case& c : cases) {
        const std::vector<WriteEvent> original = ReadOriginal(dir, c.id);
        if (original.empty()) {
            std::printf("  SKIP: %s (no reference recording)\n", c.id);
            continue;
        }
        auto m = BuildMachine("polepos.xml");
        if (!m) {
            std::printf("  SKIP: polepos.xml (ROM set not found)\n");
            return;
        }
        auto* board = dynamic_cast<NamcoPoleposMachine*>(m.get());
        Check(board != nullptr, "the machine is a Pole Position board");
        if (board == nullptr) return;
        std::vector<WriteEvent> mine;
        auto seconds = [](std::uint64_t cycles) { return static_cast<double>(cycles) / static_cast<double>(NamcoPoleposMachine::kCpuHz); };
        board->SetRegisterWriteObserverForTest([&](std::uint64_t t, std::uint16_t address, std::uint8_t value) {
            if (address >= 0x83C0 && address < 0x8400) mine.push_back({'A', seconds(t), address, value});
        });
        board->SetBusWriteObserverForTest([&](std::uint64_t t, std::uint16_t address, std::uint8_t value) {
            if (address >= 0x9000 && address < 0x9200) mine.push_back({'B', seconds(t), address, value});
        });
        board->SetEngineWriteObserverForTest([&](std::uint64_t t, int which, std::uint8_t value) {
            mine.push_back({'E', seconds(t), static_cast<std::uint16_t>(which == 0 ? 0xA200 : 0xA300), value});
        });
        SendRaw(*m, c.request);
        const std::uint64_t blocks = 3 * kBlocksPerSecond;
        for (std::uint64_t b = 0; b < blocks; ++b) m->Render(EmuDuration{Mixer::kBlockSizeFrames}, nullptr);

        // The recording starts at the poke; the original's own 06XX traffic before our first write belongs to its game, not to the request.
        // The voice request is picked up by the program's sound routine on the pass that follows the request, which depends on the
        // phase of the game's own counters: both sides are compared from the first write that selects the 52XX (9100 <- 84).
        std::vector<WriteEvent> aligned;
        if (!mine.empty()) {
            const bool voice = c.request == kVoice;
            const std::uint16_t address = voice ? 0x9100 : mine[0].address;
            const std::uint8_t value = voice ? 0x84 : mine[0].value;
            std::size_t from = 0;
            while (from < original.size() && !(original[from].kind == 'B' && original[from].address == address && original[from].value == value)) ++from;
            aligned.assign(original.begin() + static_cast<std::ptrdiff_t>(from), original.end());
            if (voice) {
                std::size_t at = 0;
                while (at < mine.size() && !(mine[at].kind == 'B' && mine[at].address == address && mine[at].value == value)) ++at;
                mine.erase(mine.begin(), mine.begin() + static_cast<std::ptrdiff_t>(std::min(at, mine.size())));
            }
        }
        const std::vector<WriteEvent>& originalEvents = aligned;
        // Compare the first events after the request: the same writes in the same order, and the same spacing in time.
        const std::size_t count = std::min<std::size_t>({mine.size(), originalEvents.size(), 600});
        Check(count >= 300, "enough writes after the request to compare");
        std::size_t different = 0, firstDifferent = count;
        double worstTime = 0.0;
        for (std::size_t i = 0; i < count; ++i) {
            const bool same = mine[i].kind == originalEvents[i].kind && mine[i].address == originalEvents[i].address && mine[i].value == originalEvents[i].value;
            if (!same) {
                ++different;
                firstDifferent = std::min(firstDifferent, i);
            }
            const double dt = std::fabs((mine[i].t - mine[0].t) - (originalEvents[i].t - originalEvents[0].t));
            worstTime = std::max(worstTime, dt);
        }
        std::printf("  %s: %zu events compared, %zu different (first at %zu), worst time difference %.3f ms\n", c.id, count, different,
                    firstDifferent, worstTime * 1000.0);
        if (different != 0) {
            for (std::size_t i = firstDifferent > 3 ? firstDifferent - 3 : 0; i < std::min(count, firstDifferent + 6); ++i) {
                std::printf("    %zu: mine %c %.6f %04X %02X   original %c %.6f %04X %02X\n", i, mine[i].kind, mine[i].t, mine[i].address, mine[i].value,
                            originalEvents[i].kind, originalEvents[i].t, originalEvents[i].address, originalEvents[i].value);
            }
        }
        Check(different == 0, "the writes are the original's, value for value and in the same order");
        Check(worstTime < 0.002, "the writes keep the original's spacing in time to within 2 ms");
    }
}
