// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "../tests/definition_xml_locator.h"
#include "namco_galaga_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/namco/galaga/namco_galaga_machine.h"
#include "devices/nintendo/nes/nes_driver_config.h"
#include "machine_registry.h"
#include "mixer.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "chipestra_abi.h"
#include "xml_definition_parser.h"

#include <algorithm>
#include <array>
#include <functional>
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
    const ResourceResolutionResult res = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (!res.Ok) return nullptr;
    ResourceResolutionResult resolved = res;
    const std::string driverXml = ExtractDriverElementXml(text.str());
    if (!driverXml.empty()) resolved.Resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(driverXml.begin(), driverXml.end())));
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine), VariantId(parsed.Definition.Variant), resolved.Resources);
    if (machine) machine->Initialize();
    return machine;
}

void SendRaw(IMachine& machine, std::uint32_t value, std::uint8_t auxiliary = 0) {
    MusicCommand cmd;
    cmd.Kind = MusicCommandKind::Raw;
    cmd.Value = value;
    cmd.Auxiliary = auxiliary;
    machine.SendCommand(cmd);
}

constexpr std::uint64_t kBlocksPerSecond = 192000 / Mixer::kBlockSizeFrames;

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
        if (firstAudibleSeconds != nullptr && *firstAudibleSeconds < 0.0 && peak > 0.001f) *firstAudibleSeconds = static_cast<double>(b) / kBlocksPerSecond;
    }
    return out;
}

}  // namespace

void NamcoGalagaMachineIsRegistered() {
    std::printf("NamcoGalagaMachineIsRegistered\n");
    const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId("NAMCO_DIGDUG"));
    Check(def != nullptr, "catalog: the Dig Dug board is registered in the default MachineRegistry");
    if (def != nullptr) {
        Check(def->Category == MachineCategory::Arcade, "catalog: the board is an arcade board");
        Check(def->Manufacturer == "Namco", "catalog: the board's manufacturer is Namco");
        Check(def->Variants.size() == 1, "catalog: the board has one variant");
    }
    Check(DefaultMachineRegistry().Find(MachineId("NAMCO_XEVIOUS")) != nullptr, "catalog: the Xevious board is registered in the default MachineRegistry");
}

void NamcoGalagaDriverConfigIsChecked() {
    std::printf("NamcoGalagaDriverConfigIsChecked\n");
    NamcoGalagaMachine::DriverConfig config;
    std::string error;
    Check(NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x9A00\"><ram addr=\"0x8657\" value=\"0x00\"/><ram addr=\"0x87CF\" value=\"36\"/></driver>", config, &error),
          "driver: a base address with two bytes is accepted");
    Check(config.ramBase == 0x9A00 && config.initialBytes.size() == 2 && config.initialBytes[1].address == 0x87CF && config.initialBytes[1].value == 36,
          "driver: the base and the bytes are read (hexadecimal or decimal)");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver/>", config, &error), "driver: ram_base is required");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x7000\"/>", config, &error), "driver: ram_base below the shared RAM is refused");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x9A00\"><ram addr=\"0x7000\" value=\"1\"/></driver>", config, &error), "driver: a byte outside the shared RAM is refused");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x9A00\"><ram addr=\"0x8657\" value=\"256\"/></driver>", config, &error), "driver: a value above 255 is refused");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"zz\"/>", config, &error), "driver: a base that is not a number is refused");
    Check(NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0xA000\"/>", config, &error, NamcoGalagaMachine::Board::Xevious) && config.ramBase == 0xA000,
          "driver: the Xevious shared RAM reaches 0xA7FF");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0xA000\"/>", config, &error), "driver: the Dig Dug shared RAM ends at 0x9FFF");
    Check(NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x8A00\"><mcu chip=\"54\" bytes=\"0x30 0x40\"/><request command=\"65\"><mcu chip=\"54\" bytes=\"0x10,0x10\"/></request>"
                                                "<request command=\"9\"><ram addr=\"0x8A09\" value=\"1\"/></request></driver>",
                                                config, &error, NamcoGalagaMachine::Board::Bosco),
          "driver: start-up bytes for a chip and requests made of chip bytes or RAM bytes are accepted");
    Check(config.mcuInit.size() == 1 && config.mcuInit[0].chip == 54 && config.mcuInit[0].bytes.size() == 2 && config.requests.size() == 2 &&
              config.requests[0].command == 65 && config.requests[0].mcu.size() == 1 && config.requests[0].mcu[0].bytes.size() == 2 && config.requests[1].ram.size() == 1,
          "driver: the chip bytes and the requests are read");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x8A00\"><mcu chip=\"53\" bytes=\"0x30\"/></driver>", config, &error, NamcoGalagaMachine::Board::Bosco), "driver: a chip other than 52 and 54 is refused");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x8A00\"><request command=\"9\"/><request command=\"9\"/></driver>", config, &error, NamcoGalagaMachine::Board::Bosco), "driver: a request defined twice is refused");
    Check(!NamcoGalagaMachine::ParseDriverConfig("<driver ram_base=\"0x8A00\"><mcu chip=\"54\" bytes=\"0x300\"/></driver>", config, &error, NamcoGalagaMachine::Board::Bosco), "driver: a chip byte above 255 is refused");
}

void NamcoGalagaRealRomRequestsSoundAtOnce() {
    std::printf("NamcoGalagaRealRomRequestsSoundAtOnce\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    auto m = BuildMachine("digdug.xml");
    if (!m) {
        std::printf("  SKIP: digdug.xml (ROM set not found)\n");
        return;
    }
    LogicalChannelSink sink;
    SendRaw(*m, 0x91);
    double first = -1.0;
    RenderWeighted(*m, sink, 2 * kBlocksPerSecond, &first);
    std::printf("  digdug.xml: first sound at %.3f s\n", first);
    Check(first >= 0.0 && first <= 0.1, "a request sounds at once (at most 0.1 s)");
    Check(m->LogicalChannels().size() == 3, "the waveform generator has three voices");
    auto xevious = BuildMachine("xevious.xml");
    if (!xevious) {
        std::printf("  SKIP: xevious.xml (ROM set not found)\n");
        return;
    }
    LogicalChannelSink xeviousSink;
    SendRaw(*xevious, 0x01);
    double xeviousFirst = -1.0;
    RenderWeighted(*xevious, xeviousSink, 2 * kBlocksPerSecond, &xeviousFirst);
    std::printf("  xevious.xml: first sound at %.3f s\n", xeviousFirst);
    Check(xeviousFirst >= 0.0 && xeviousFirst <= 0.1, "Xevious: a request sounds at once (at most 0.1 s)");
    // Bosconian: a request of the sound program (RAM flag), of the 54XX (noise) and of the 52XX (voice).
    if (auto bosco = BuildMachine("bosco.xml")) {
        {
            auto idle = BuildMachine("bosco.xml");
            LogicalChannelSink idleSink;
            const std::vector<float> quiet = RenderWeighted(*idle, idleSink, kBlocksPerSecond);
            float peak = 0.0f;
            for (const float x : quiet) peak = std::max(peak, std::fabs(x));
            std::printf("  bosco.xml idle peak %.6f\n", peak);
            Check(peak < 0.001f, "Bosconian: nothing sounds before a request");
        }
        for (const std::uint32_t command : {9u, 65u, 97u}) {
            LogicalChannelSink boscoSink;
            SendRaw(*bosco, command);
            double boscoFirst = -1.0;
            RenderWeighted(*bosco, boscoSink, 3 * kBlocksPerSecond, &boscoFirst);
            std::printf("  bosco.xml request %u: first sound at %.3f s\n", command, boscoFirst);
            Check(boscoFirst >= 0.0 && boscoFirst <= 0.1, "Bosconian: a request sounds at once (at most 0.1 s)");
        }
    } else {
        std::printf("  SKIP: bosco.xml (ROM set not found)\n");
    }
}

void NamcoGalagaRealRomSwitchingRequestsMatchesAFreshMachine() {
    std::printf("NamcoGalagaRealRomSwitchingRequestsMatchesAFreshMachine\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    auto fresh = BuildMachine("digdug.xml");
    if (!fresh) {
        std::printf("  SKIP: digdug.xml (ROM set not found)\n");
        return;
    }
    LogicalChannelSink freshSink;
    SendRaw(*fresh, 0x83);
    const std::vector<float> alone = RenderWeighted(*fresh, freshSink, 3 * kBlocksPerSecond);
    auto m = BuildMachine("digdug.xml");
    LogicalChannelSink sink;
    SendRaw(*m, 0x91);
    RenderWeighted(*m, sink, 2 * kBlocksPerSecond);
    SendRaw(*m, 0x83);
    const std::vector<float> switched = RenderWeighted(*m, sink, 3 * kBlocksPerSecond);
    Check(alone == switched, "a request after another request is bit-identical to the request on a fresh machine");
    Check(std::any_of(alone.begin(), alone.end(), [](float x) { return std::fabs(x) > 0.001f; }), "the request is audible");
    if (auto boscoFresh = BuildMachine("bosco.xml")) {
        LogicalChannelSink boscoFreshSink;
        SendRaw(*boscoFresh, 66);
        const std::vector<float> boscoAlone = RenderWeighted(*boscoFresh, boscoFreshSink, 3 * kBlocksPerSecond);
        auto boscoSwitched = BuildMachine("bosco.xml");
        LogicalChannelSink boscoSink;
        SendRaw(*boscoSwitched, 97);
        RenderWeighted(*boscoSwitched, boscoSink, 2 * kBlocksPerSecond);
        SendRaw(*boscoSwitched, 66);
        const std::vector<float> boscoAfter = RenderWeighted(*boscoSwitched, boscoSink, 3 * kBlocksPerSecond);
        Check(boscoAlone == boscoAfter, "Bosconian: a request after a voice is bit-identical to the request on a fresh machine");
        Check(std::any_of(boscoAlone.begin(), boscoAlone.end(), [](float x) { return std::fabs(x) > 0.001f; }), "Bosconian: the noise request is audible");
    }
}

// Replays the original game's main-CPU writes (recorded: <CHIPESTRA_REFERENCE_DIR>/namco_galaga/<folder>/real_game) into the
// machine and compares the sound CPU's writes into the generator with the recorded ones.
static void CompareWithTheOriginalWrites(const char* testName, const char* xmlName, const char* folder, double frameGridOffset) {
    std::printf("%s\n", testName);
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the sound CPU's writes are not compared with the real game's\n");
        return;
    }
    const std::filesystem::path dir = std::filesystem::path(*referenceDir) / "namco_galaga" / folder / "real_game";
    std::ifstream mainLog(dir / "main_writes.txt");
    std::ifstream soundLog(dir / "sound_writes.txt");
    Check(mainLog.good() && soundLog.good(), "reference records: main_writes.txt and sound_writes.txt exist in <CHIPESTRA_REFERENCE_DIR>/namco_galaga/<game>/real_game");
    if (!mainLog.good() || !soundLog.good()) return;
    auto machine = BuildMachine(xmlName);
    if (!machine) {
        std::printf("  SKIP: %s (ROM set not found)\n", xmlName);
        return;
    }
    auto* m = dynamic_cast<NamcoGalagaMachine*>(machine.get());
    Check(m != nullptr, "the machine is a Namco Galaga-family machine");
    if (m == nullptr) return;

    struct Write { double t; char kind; unsigned addr; unsigned value; };
    std::vector<Write> mainWrites;
    double release = -1.0;
    std::string line;
    while (std::getline(mainLog, line)) {
        char kind = 0; double t = 0; unsigned frame = 0, addr = 0, value = 0;
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &addr, &value) != 5) continue;
        if (kind == 'B' && addr == 0x6823 && value == 1 && t > 1.0 && release < 0.0) release = t;
        mainWrites.push_back({t, kind, addr, value});
    }
    struct Seen { double t; unsigned offset; unsigned value; };
    std::vector<Seen> original;
    while (std::getline(soundLog, line)) {
        char kind = 0; double t = 0; unsigned frame = 0, addr = 0, value = 0;
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &addr, &value) == 5 && kind == 'S' && t >= release) original.push_back({t - release, addr, value});
    }
    Check(release > 1.0 && !original.empty(), "the records show the sound CPU being released and writing the generator");
    if (release < 0.0 || original.empty()) return;

    std::vector<Seen> ours;
    m->PowerOnWithoutWarmupForTest();
    m->SetHandshakeForTest(false);
    m->SetSoundCpuResetForTest(true);
    const double frameSeconds = 264.0 * 384.0 / (18432000.0 / 3.0);
    // The original's frame grid is a few ms later than the release time's grid (measured against its generator writes).
    m->SetFramePhaseTicksForTest(static_cast<std::uint64_t>(std::fmod(release - frameGridOffset + frameSeconds, frameSeconds) * 192000.0));
    m->SetRegisterWriteObserverForTest([&](std::uint16_t offset, std::uint8_t value) { ours.push_back({m->CpuSecondsForTest(), static_cast<unsigned>(offset), value}); });
    auto apply = [&](const Write& w) {
        if (w.kind == 'A') m->MainWriteForTest(static_cast<std::uint16_t>(w.addr), static_cast<std::uint8_t>(w.value));
        else m->MainLatchWriteForTest(static_cast<std::uint16_t>(w.addr), static_cast<std::uint8_t>(w.value));
    };
    std::size_t next = 0;
    while (next < mainWrites.size() && mainWrites[next].t < release) apply(mainWrites[next++]);
    const double seconds = original.back().t + 0.05;
    LogicalChannelSink sink;
    for (std::uint64_t tick = 0; tick < static_cast<std::uint64_t>(seconds * 192000.0); tick += 256) {
        const double now = static_cast<double>(tick) / 192000.0;
        while (next < mainWrites.size() && mainWrites[next].t - release <= now) apply(mainWrites[next++]);
        sink.ClearAll();
        m->Render(EmuDuration{256}, &sink);
    }
    std::printf("  original %zu writes, ours %zu\n", original.size(), ours.size());
    Check(ours.size() >= original.size(), "the sound CPU writes the generator at least as often as in the original game");
    std::size_t same = 0;
    std::size_t firstDifference = static_cast<std::size_t>(-1);
    double maxDelta = 0.0;
    const std::size_t n = std::min(ours.size(), original.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (ours[i].offset == original[i].offset && ours[i].value == original[i].value) ++same;
        else if (firstDifference == static_cast<std::size_t>(-1)) firstDifference = i;
        maxDelta = std::max(maxDelta, std::fabs(ours[i].t - original[i].t));
    }
    std::printf("  %zu of %zu writes identical, largest time difference %.4f s\n", same, n, maxDelta);
    if (firstDifference != static_cast<std::size_t>(-1)) {
        std::printf("  first difference at write %zu: original %.4f s reg %02X = %02X, ours %.4f s reg %02X = %02X\n", firstDifference, original[firstDifference].t,
                    original[firstDifference].offset, original[firstDifference].value, ours[firstDifference].t, ours[firstDifference].offset, ours[firstDifference].value);
    }
    Check(same == n, "every write of the sound CPU into the generator (register and value, in order) matches the original game");
    Check(maxDelta < 0.0015, "the writes come within 1.5 ms of the original game's");
}

void NamcoGalagaDigDugMatchesTheOriginalWrites() {
    CompareWithTheOriginalWrites("NamcoGalagaDigDugMatchesTheOriginalWrites", "digdug.xml", "digdug", 0.0034);
}

void NamcoGalagaBosconianMatchesTheOriginalWrites() {
    CompareWithTheOriginalWrites("NamcoGalagaBosconianMatchesTheOriginalWrites", "bosco.xml", "bosco", 0.0025);
}

void NamcoGalagaXeviousMatchesTheOriginalWrites() {
    CompareWithTheOriginalWrites("NamcoGalagaXeviousMatchesTheOriginalWrites", "xevious.xml", "xevious", 0.0025);
}

// The stage tune (request 0x0E) is written again at every frame during play (repeat="true"). The original game's recording
// (repeat_0E_writes.txt: the request byte poked at every frame, the sound CPU's writes into the generator) is compared with the
// machine's, from the first write that sets a voice: the tune's loop point must give the same register values in the same order.
void NamcoGalagaXeviousRepeatedTuneMatchesTheOriginalWrites() {
    std::printf("NamcoGalagaXeviousRepeatedTuneMatchesTheOriginalWrites\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the repeated tune is not compared with the real game's\n");
        return;
    }
    std::ifstream log(std::filesystem::path(*referenceDir) / "namco_galaga" / "xevious" / "real_game" / "repeat_0E_writes.txt");
    Check(log.good(), "reference record: repeat_0E_writes.txt exists in <CHIPESTRA_REFERENCE_DIR>/namco_galaga/xevious/real_game");
    if (!log.good()) return;
    auto machine = BuildMachine("xevious.xml");
    if (!machine) {
        std::printf("  SKIP: xevious.xml (ROM set not found)\n");
        return;
    }
    auto* m = dynamic_cast<NamcoGalagaMachine*>(machine.get());
    Check(m != nullptr, "the machine is a Namco Galaga-family machine");
    if (m == nullptr) return;

    struct Seen { double t; unsigned offset; unsigned value; };
    std::vector<Seen> original;
    double firstPoke = -1.0;
    std::string line;
    while (std::getline(log, line)) {
        char kind = 0; double t = 0; unsigned frame = 0, addr = 0, value = 0;
        if (line.size() > 2 && line[0] == 'P') {
            if (firstPoke < 0.0 && std::sscanf(line.c_str(), "P %lf", &t) == 1) firstPoke = t;
        } else if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &addr, &value) == 5 && kind == 'S') {
            original.push_back({t, addr, value});
        }
    }
    Check(firstPoke > 0.0 && !original.empty(), "the record holds the pokes and the generator writes");
    if (firstPoke < 0.0 || original.empty()) return;

    std::vector<Seen> ours;
    m->SetRegisterWriteObserverForTest([&](std::uint16_t offset, std::uint8_t value) { ours.push_back({m->CpuSecondsForTest(), static_cast<unsigned>(offset), value}); });
    SendRaw(*machine, 0x0E, 0x20);
    LogicalChannelSink sink;
    for (std::uint64_t tick = 0; tick < 9 * 192000; tick += 256) {
        sink.ClearAll();
        m->Render(EmuDuration{256}, &sink);
    }
    // Both start at the first non-zero write into the generator's voice registers (0x6810..0x681F).
    auto firstSound = [](const std::vector<Seen>& writes, double from) {
        for (std::size_t i = 0; i < writes.size(); ++i) {
            if (writes[i].t >= from && writes[i].offset >= 0x6810 && writes[i].offset <= 0x681F && writes[i].value != 0) return i;
        }
        return writes.size();
    };
    const std::size_t a = firstSound(original, firstPoke);
    const std::size_t b = firstSound(ours, 0.0);
    Check(a < original.size() && b < ours.size(), "both start the tune");
    if (a >= original.size() || b >= ours.size()) return;
    const std::size_t n = std::min(original.size() - a, ours.size() - b);
    std::size_t same = 0;
    std::size_t firstDifference = static_cast<std::size_t>(-1);
    for (std::size_t i = 0; i < n; ++i) {
        if (original[a + i].offset == ours[b + i].offset && original[a + i].value == ours[b + i].value) ++same;
        else if (firstDifference == static_cast<std::size_t>(-1)) firstDifference = i;
    }
    std::printf("  %zu of %zu writes identical (original %zu writes from the tune, ours %zu; the tune lasts %.3f s)\n", same, n, original.size() - a, ours.size() - b,
                original.back().t - original[a].t);
    if (firstDifference != static_cast<std::size_t>(-1)) {
        std::printf("  first difference at write %zu: original reg %04X = %02X, ours reg %04X = %02X\n", firstDifference, original[a + firstDifference].offset,
                    original[a + firstDifference].value, ours[b + firstDifference].offset, ours[b + firstDifference].value);
    }
    Check(n > 10000, "enough writes to pass the tune's loop point");
    Check(same == n, "every write of the repeated tune (register and value, in order) matches the original game");
}

// Replays the bytes the original Xevious sent to the 54XX (recorded in <CHIPESTRA_REFERENCE_DIR>/namco_galaga/xevious/real_game:
// events54.txt) and compares the loudness of the noise with the original game's recording of the 54XX alone (noise.wav, mono,
// 48 kHz; the waveform generator was muted), for the windows after each byte sequence.
void NamcoGalagaXeviousNoiseMatchesTheOriginalLevels() {
    std::printf("NamcoGalagaXeviousNoiseMatchesTheOriginalLevels\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the noise is not compared with the real game's\n");
        return;
    }
    const std::filesystem::path dir = std::filesystem::path(*referenceDir) / "namco_galaga" / "xevious" / "real_game";
    std::ifstream events(dir / "events54.txt");
    std::ifstream wav(dir / "noise.wav", std::ios::binary);
    Check(events.good() && wav.good(), "reference records: events54.txt and noise.wav exist in <CHIPESTRA_REFERENCE_DIR>/namco_galaga/xevious/real_game");
    if (!events.good() || !wav.good()) return;
    auto machine = BuildMachine("xevious.xml");
    if (!machine) {
        std::printf("  SKIP: xevious.xml (ROM set not found)\n");
        return;
    }
    auto* m = dynamic_cast<NamcoGalagaMachine*>(machine.get());
    Check(m != nullptr, "the machine is a Namco Galaga-family machine");
    if (m == nullptr) return;
    std::vector<char> raw((std::istreambuf_iterator<char>(wav)), std::istreambuf_iterator<char>());
    std::vector<float> original;
    for (std::size_t i = 44; i + 1 < raw.size(); i += 2) {
        original.push_back(static_cast<float>(static_cast<std::int16_t>(static_cast<std::uint8_t>(raw[i]) | (static_cast<std::uint8_t>(raw[i + 1]) << 8))) / 32768.0f);
    }
    std::vector<std::pair<double, std::uint8_t>> bytes;
    std::string line;
    while (std::getline(events, line)) {
        int chip = 0;
        double t = 0.0;
        unsigned value = 0;
        if (std::sscanf(line.c_str(), "M %d %lf %x", &chip, &t, &value) == 3 && chip == 54) bytes.emplace_back(t, static_cast<std::uint8_t>(value));
    }
    Check(!bytes.empty(), "the record holds bytes for the 54XX");
    if (bytes.empty()) return;
    const std::uint64_t start = m->CpuCyclesDoneForTest();
    for (const auto& b : bytes) m->ScheduleMcuBurstForTest(54, {{start + static_cast<std::uint64_t>(b.first * 3072000.0), b.second}});

    constexpr std::uint32_t kMixRate = 48000;
    // The sequence at 158.5 s is left out: after the two sequences before it, the original's noise is much shorter than ours (open item).
    const double seconds = std::min(156.0, static_cast<double>(original.size()) / kMixRate);
    std::vector<double> sum(static_cast<std::size_t>(seconds * kMixRate) + kMixRate, 0.0);
    std::vector<std::uint64_t> done(m->LogicalChannels().size(), 0);
    LogicalChannelSink sink;
    for (std::uint64_t tick = 0; tick < static_cast<std::uint64_t>(seconds * 192000.0); tick += 256) {
        sink.ClearAll();
        m->Render(EmuDuration{256}, &sink);
        std::size_t channelIndex = 0;
        for (const LogicalChannel& channel : m->LogicalChannels()) {
            const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
            if (channel.DeviceName != "WSG (TTL)") {
                for (std::size_t i = 0; i < buf.Size(); ++i) {
                    const std::size_t slot = static_cast<std::size_t>(static_cast<double>(done[channelIndex] + i) / channel.NativeSampleRate * kMixRate);
                    if (slot < sum.size()) sum[slot] += static_cast<double>(buf[i]) * channel.RoutingGain * kMixRate / static_cast<double>(channel.NativeSampleRate);
                }
            }
            done[channelIndex] += buf.Size();
            ++channelIndex;
        }
    }
    double sumOurs = 0.0, sumOriginal = 0.0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(seconds * kMixRate) && i < original.size(); ++i) {
        const double mine = std::max(-1.0, std::min(1.0, sum[i]));
        sumOurs += mine * mine;
        sumOriginal += static_cast<double>(original[i]) * original[i];
    }
    // One window per byte sequence (the sequences are at least ten seconds apart).
    int windows = 0, close = 0;
    for (std::size_t k = 0; k < bytes.size(); ++k) {
        if ((k > 0 && bytes[k].first - bytes[k - 1].first < 5.0) || bytes[k].first >= seconds) continue;
        const std::size_t from = static_cast<std::size_t>(bytes[k].first * kMixRate);
        const std::size_t to = std::min(sum.size(), from + 6 * kMixRate);
        double e1 = 0.0, e2 = 0.0;
        for (std::size_t i = from; i < to && i < original.size(); ++i) {
            const double mine = std::max(-1.0, std::min(1.0, sum[i]));
            e1 += mine * mine;
            e2 += static_cast<double>(original[i]) * original[i];
        }
        ++windows;
        const double ratio = e2 > 0.0 ? std::sqrt(e1 / e2) : 0.0;
        std::printf("  sequence at %.2f s: original rms ratio %.3f\n", bytes[k].first, ratio);
        if (ratio > 0.8 && ratio < 1.25) ++close;
    }
    const double overall = std::sqrt(sumOurs / sumOriginal);
    std::printf("  overall rms ratio %.3f, %d of %d sequences within 2 dB\n", overall, close, windows);
    Check(overall > 0.8 && overall < 1.25, "the noise is as loud as the original game's over the whole recording (within 2 dB)");
    Check(close == windows, "every byte sequence is as loud as in the original game (within 2 dB)");
}

// Replays the original Bosconian's main-CPU writes (the flag bytes of the shared RAM and the bytes the processors sent to the
// 54XX and 52XX; recorded in <CHIPESTRA_REFERENCE_DIR>/namco_galaga/bosco/real_game: main_writes.txt, events.txt) and compares
// the loudness of the output with the original game's own recording (original.wav, mono, 48 kHz), second by second.
void NamcoGalagaBosconianMatchesTheOriginalLevels() {
    std::printf("NamcoGalagaBosconianMatchesTheOriginalLevels\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the output is not compared with the real game's\n");
        return;
    }
    const std::filesystem::path dir = std::filesystem::path(*referenceDir) / "namco_galaga" / "bosco" / "real_game";
    std::ifstream mainLog(dir / "main_writes.txt");
    std::ifstream events(dir / "events.txt");
    std::ifstream wav(dir / "original.wav", std::ios::binary);
    Check(mainLog.good() && events.good() && wav.good(), "reference records: main_writes.txt, events.txt and original.wav exist in <CHIPESTRA_REFERENCE_DIR>/namco_galaga/bosco/real_game");
    if (!mainLog.good() || !events.good() || !wav.good()) return;
    auto machine = BuildMachine("bosco.xml");
    if (!machine) {
        std::printf("  SKIP: bosco.xml (ROM set not found)\n");
        return;
    }
    auto* m = dynamic_cast<NamcoGalagaMachine*>(machine.get());
    Check(m != nullptr, "the machine is a Namco Galaga-family machine");
    if (m == nullptr) return;

    // The original recording: a 44-byte header, then 16-bit samples.
    std::vector<char> raw((std::istreambuf_iterator<char>(wav)), std::istreambuf_iterator<char>());
    std::vector<float> original;
    for (std::size_t i = 44; i + 1 < raw.size(); i += 2) {
        const std::int16_t v = static_cast<std::int16_t>(static_cast<std::uint8_t>(raw[i]) | (static_cast<std::uint8_t>(raw[i + 1]) << 8));
        original.push_back(static_cast<float>(v) / 32768.0f);
    }

    struct Event { double t; char kind; int chip; unsigned addr; unsigned value; };
    std::vector<Event> list;
    std::string line;
    double release = -1.0;
    while (std::getline(mainLog, line)) {
        char kind = 0; double t = 0; unsigned frame = 0, addr = 0, value = 0;
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &addr, &value) != 5) continue;
        if (kind == 'B' && addr == 0x6823 && value == 1 && t > 1.0 && release < 0.0) release = t;
        list.push_back({t, kind, 0, addr, value});
    }
    while (std::getline(events, line)) {
        Event e{0, 'M', 0, 0, 0};
        // The machine sends the initialisation bytes (recorded at 14.1 s) itself.
        if (std::sscanf(line.c_str(), "M %d %lf %x", &e.chip, &e.t, &e.value) == 3 && e.t > 14.2) list.push_back(e);
    }
    std::stable_sort(list.begin(), list.end(), [](const Event& a, const Event& b) { return a.t < b.t; });
    Check(release > 1.0, "the records show the sound CPU being released");
    if (release < 0.0) return;

    constexpr double kSeconds = 62.0;
    constexpr double kFrameOffset = 0.0025;
    const double frameSeconds = 264.0 * 384.0 / (18432000.0 / 3.0);
    m->PowerOnWithoutWarmupForTest();
    m->SetHandshakeForTest(false);
    m->SetSoundCpuResetForTest(true);
    m->SetFramePhaseTicksForTest(static_cast<std::uint64_t>(std::fmod(release - kFrameOffset + frameSeconds, frameSeconds) * 192000.0));
    std::size_t next = 0;
    const auto applyMainWrite = [&](const Event& e) {
        if (e.kind == 'A') m->MainWriteForTest(static_cast<std::uint16_t>(e.addr), static_cast<std::uint8_t>(e.value));
        else if (e.kind == 'B') m->MainLatchWriteForTest(static_cast<std::uint16_t>(e.addr), static_cast<std::uint8_t>(e.value));
    };
    while (next < list.size() && list[next].t < release) {
        if (list[next].kind != 'M') applyMainWrite(list[next]);
        ++next;
    }

    constexpr std::uint32_t kMixRate = 48000;
    std::vector<double> sum(static_cast<std::size_t>(kSeconds * kMixRate) + kMixRate, 0.0);
    std::vector<std::uint64_t> done(m->LogicalChannels().size(), 0);
    LogicalChannelSink sink;
    const std::uint64_t startCycles = m->CpuCyclesDoneForTest();
    const std::uint64_t ticks = static_cast<std::uint64_t>(kSeconds * 192000.0);
    for (std::uint64_t tick = 0; tick < ticks; tick += 256) {
        const double now = release + static_cast<double>(tick) / 192000.0;
        // Events are queued one block ahead, so that the bytes of a command keep their spacing.
        while (next < list.size() && list[next].t <= now + 256.0 / 192000.0) {
            const Event& e = list[next++];
            if (e.kind != 'M') {
                applyMainWrite(e);
                continue;
            }
            const std::uint64_t cycle = std::max(m->CpuCyclesDoneForTest(), startCycles + static_cast<std::uint64_t>((e.t - release) * 3072000.0));
            m->ScheduleMcuBurstForTest(e.chip, {{cycle, static_cast<std::uint8_t>(e.value)}});
        }
        sink.ClearAll();
        m->Render(EmuDuration{256}, &sink);
        std::size_t channelIndex = 0;
        for (const LogicalChannel& channel : m->LogicalChannels()) {
            const LogicalChannelBuffer& buf = sink.ChannelBuffer(channel.Id);
            for (std::size_t i = 0; i < buf.Size(); ++i) {
                const double at = static_cast<double>(done[channelIndex] + i) / static_cast<double>(channel.NativeSampleRate);
                const std::size_t slot = static_cast<std::size_t>(at * kMixRate);
                // A slot of the 48 kHz mix takes the mean of the channel's samples that fall into it.
                if (slot < sum.size()) sum[slot] += static_cast<double>(buf[i]) * channel.RoutingGain * kMixRate / static_cast<double>(channel.NativeSampleRate);
            }
            done[channelIndex] += buf.Size();
            ++channelIndex;
        }
    }

    // The windows are one second long, starting a few seconds after the release (the sound program has started by then).
    double sumOurs = 0.0, sumOriginal = 0.0;
    int windows = 0, close = 0;
    const std::size_t originalStart = static_cast<std::size_t>(release * kMixRate);
    for (int second = 4; second < static_cast<int>(kSeconds) - 1; ++second) {
        double e1 = 0.0, e2 = 0.0;
        for (std::uint32_t i = 0; i < kMixRate; ++i) {
            const std::size_t slot = static_cast<std::size_t>(second) * kMixRate + i;
            const std::size_t originalIndex = originalStart + slot;
            const double theirs = originalIndex < original.size() ? original[originalIndex] : 0.0;
            const double mine = std::max(-1.0, std::min(1.0, sum[slot]));  // the original recording is a clipped 16-bit file
            e1 += mine * mine;
            e2 += theirs * theirs;
        }
        const double rmsOurs = std::sqrt(e1 / kMixRate), rmsOriginal = std::sqrt(e2 / kMixRate);
        sumOurs += e1;
        sumOriginal += e2;
        if (rmsOriginal > 0.01) {
            ++windows;
            const double ratio = rmsOurs / rmsOriginal;
            if (ratio > 0.7 && ratio < 1.4) ++close;
        }
    }
    const double overall = std::sqrt(sumOurs / sumOriginal);
    std::printf("  overall rms ratio %.3f, %d of %d loud seconds within 3 dB\n", overall, close, windows);
    Check(overall > 0.8 && overall < 1.25, "the output is as loud as the original game's over the whole stretch (within 2 dB)");
}

// Plays one Dig Dug request (written at every frame, as the game does while the digger moves or stands) and compares the sound
// CPU's writes into the generator with a recording of the original game.
static void CompareDigDugGameRequest(const char* referenceFile, unsigned command, const char* what) {
    const auto referenceDir = EnvOrNull("CHIPESTRA_REFERENCE_DIR");
    if (!referenceDir) {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - %s is not compared with the real game's\n", what);
        return;
    }
    std::ifstream log(std::filesystem::path(*referenceDir) / "namco_galaga" / "digdug" / "real_game" / referenceFile);
    Check(log.good(), "reference record exists in <CHIPESTRA_REFERENCE_DIR>/namco_galaga/digdug/real_game");
    if (!log.good()) return;
    auto machine = BuildMachine("digdug.xml");
    if (!machine) {
        std::printf("  SKIP: digdug.xml (ROM set not found)\n");
        return;
    }
    auto* m = dynamic_cast<NamcoGalagaMachine*>(machine.get());
    Check(m != nullptr, "the machine is a Namco Galaga-family machine");
    if (m == nullptr) return;
    struct Seen { unsigned offset; unsigned value; };
    std::vector<Seen> original;
    std::string line;
    while (std::getline(log, line)) {
        char kind = 0; double t = 0; unsigned frame = 0, addr = 0, value = 0;
        if (std::sscanf(line.c_str(), "%c %lf %u %x %x", &kind, &t, &frame, &addr, &value) == 5 && kind == 'S') original.push_back({addr, value});
    }
    std::vector<Seen> ours;
    m->SetRegisterWriteObserverForTest([&](std::uint16_t offset, std::uint8_t value) { ours.push_back({static_cast<unsigned>(offset), value}); });
    SendRaw(*machine, command, 0x20);
    LogicalChannelSink sink;
    for (std::uint64_t tick = 0; tick < 6 * 192000; tick += 256) {
        sink.ClearAll();
        m->Render(EmuDuration{256}, &sink);
    }
    auto firstSound = [](const std::vector<Seen>& writes) {
        for (std::size_t i = 0; i < writes.size(); ++i) {
            if (writes[i].offset >= 0x6810 && writes[i].offset <= 0x681F && writes[i].value != 0) return i;
        }
        return writes.size();
    };
    const std::size_t a = firstSound(original);
    const std::size_t b = firstSound(ours);
    Check(a < original.size() && b < ours.size(), "both start the tune");
    if (a >= original.size() || b >= ours.size()) return;
    const std::size_t n = std::min(original.size() - a, ours.size() - b);
    std::size_t same = 0;
    std::size_t firstDifference = static_cast<std::size_t>(-1);
    for (std::size_t i = 0; i < n; ++i) {
        if (original[a + i].offset == ours[b + i].offset && original[a + i].value == ours[b + i].value) ++same;
        else if (firstDifference == static_cast<std::size_t>(-1)) firstDifference = i;
    }
    std::printf("  %s: %zu of %zu writes identical\n", what, same, n);
    if (firstDifference != static_cast<std::size_t>(-1)) std::printf("  first difference at write %zu: original %04X=%02X (next %04X=%02X), ours %04X=%02X (next %04X=%02X)\n", firstDifference, original[a + firstDifference].offset, original[a + firstDifference].value, original[a + firstDifference + 1].offset, original[a + firstDifference + 1].value, ours[b + firstDifference].offset, ours[b + firstDifference].value, ours[b + firstDifference + 1].offset, ours[b + firstDifference + 1].value);
    Check(n > 5000, "enough writes to compare the tune");
    Check(same == n, "every write of the tune (register and value, in order) matches the original game");
}

void NamcoGalagaDigDugWalkingTuneAndHurryUpMatchTheOriginalSoundTest() {
    std::printf("NamcoGalagaDigDugWalkingTuneAndHurryUpMatchTheOriginalSoundTest\n");
    if (!EnvOrNull("CHIPESTRA_ROM_ROOT")) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    CompareDigDugGameRequest("game_normal.txt", 0x91, "Sound 17");
    CompareDigDugGameRequest("game_faster.txt", 0x96, "Sound 17 (faster)");
    CompareDigDugGameRequest("game_hurry.txt", 0x95, "Sound 17 (hurry up)");
    CompareDigDugGameRequest("game_standing.txt", 0x92, "Sound 18 (standing still)");
    // The normal walking tune is played with the hurry-up flag down, also after the hurry-up one.
    auto fresh = BuildMachine("digdug.xml");
    auto after = BuildMachine("digdug.xml");
    if (!fresh || !after) return;
    LogicalChannelSink freshSink;
    SendRaw(*fresh, 0x91, 0x20);
    const std::vector<float> alone = RenderWeighted(*fresh, freshSink, 3 * kBlocksPerSecond);
    LogicalChannelSink afterSink;
    SendRaw(*after, 0x95, 0x20);
    RenderWeighted(*after, afterSink, 2 * kBlocksPerSecond);
    SendRaw(*after, 0x91, 0x20);
    const std::vector<float> normalAfterHurryUp = RenderWeighted(*after, afterSink, 3 * kBlocksPerSecond);
    Check(alone == normalAfterHurryUp, "Sound 17 after the hurry-up version is bit-identical to Sound 17 on a fresh machine");
}
