// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Tests of the Model 2 sound board (a 68000 and an SCSP): the machine's definition and, with the real ROMs and the recording of the
// original, the register writes of the sound 68000.
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "model2_scsp_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/sega/model2/model2_scsp_machine.h"
#include "devices/sound/scsp/scsp_core.h"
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
#include <map>
#include <fstream>
#include <memory>
#include <optional>
#include "devices/nintendo/nes/nes_driver_config.h"
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr std::uint64_t kTicksPerSecond = kNativeRuntimeTickRateHz;

const char* GetEnvVar(const char* name) {
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    return std::getenv(name);
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
}

std::string ReadWholeFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

std::string ExtractDriverElement(const std::string& text) {
    return ExtractDriverElementXml(text);   // up to the closing tag when the element has <set> children
}

void RenderSeconds(IMachine& machine, LogicalChannelSink& sink, double seconds) {
    const std::uint64_t ticks = static_cast<std::uint64_t>(seconds * static_cast<double>(kTicksPerSecond));
    for (std::uint64_t done = 0; done < ticks; done += Mixer::kBlockSizeFrames) {
        sink.ClearAll();
        machine.Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
    }
}

struct ScspWrite {
    double seconds = 0.0;
    std::uint32_t offset = 0;
    std::uint16_t data = 0;
    std::uint16_t mask = 0;
};

std::vector<std::pair<double, std::uint8_t>> ReadMidiLog(const std::filesystem::path& path) {
    std::vector<std::pair<double, std::uint8_t>> bytes;
    std::ifstream in(path);
    double seconds = 0.0;
    std::string hex;
    while (in >> seconds >> hex) bytes.emplace_back(seconds, static_cast<std::uint8_t>(std::stoul(hex, nullptr, 16)));
    return bytes;
}

std::vector<ScspWrite> ReadScspLog(const std::filesystem::path& path, double limitSeconds) {
    std::vector<ScspWrite> writes;
    std::ifstream in(path);
    double seconds = 0.0;
    std::string offset, data, mask;
    while (in >> seconds >> offset >> data >> mask) {
        if (seconds > limitSeconds) break;
        writes.push_back({seconds, static_cast<std::uint32_t>(std::stoul(offset, nullptr, 16)),
                          static_cast<std::uint16_t>(std::stoul(data, nullptr, 16)), static_cast<std::uint16_t>(std::stoul(mask, nullptr, 16))});
    }
    return writes;
}

// A register write as the SCSP sees it: the bytes the access covers.
std::uint32_t Effective(const ScspWrite& w) { return static_cast<std::uint32_t>(w.data & w.mask); }

}  // namespace

void Model2ScspMachineIsRegisteredAndPlaysFromRealRoms() {
    std::printf("Model2ScspMachineIsRegisteredAndPlaysFromRealRoms\n");
    const MachineDefinition* definition = DefaultMachineRegistry().Find(MachineId("SEGA_MODEL2"));
    Check(definition != nullptr, "SEGA_MODEL2 is registered");
    if (definition == nullptr) return;
    bool hasScsp = false;
    for (const MachineVariant& variant : definition->Variants) hasScsp = hasScsp || variant.Id.Value() == "MODEL2_SCSP";
    Check(hasScsp, "SEGA_MODEL2 has the variant MODEL2_SCSP");
    std::unique_ptr<IMachine> empty = DefaultMachineRegistry().Create(MachineId("SEGA_MODEL2"), VariantId("MODEL2_SCSP"), MachineResources{});
    Check(empty != nullptr, "the variant creates a Machine without resources");
    if (empty) Check(empty->LogicalChannels().empty() || empty->LogicalChannels().size() == Model2ScspMachine::kChannelCount, "its channels are the 32 slots and the DSP, or none before Initialize()");
}

void Model2ScspMachineBuildsTheMessageOfATrackAndItsSet() {
    std::printf("Model2ScspMachineBuildsTheMessageOfATrackAndItsSet\n");
    Model1DriverConfig config;
    std::string error;
    Check(ParseModel1DriverConfig("<driver midi=\"AD 10 $S\" midi1=\"$K $S $V\" requests=\"1\" warmup_ms=\"0\"><set id=\"a\" status=\"9D\" velocity=\"2D\"/></driver>", config, &error), "the driver parses");
    auto bytesOf = [&](std::uint8_t value, std::uint8_t auxiliary) {
        Model2ScspMachine machine(std::vector<std::uint8_t>(0x80000, 0), std::vector<std::uint8_t>(0x1000, 0), config);
        machine.Initialize();
        MusicCommand command;
        command.Kind = MusicCommandKind::Raw;
        command.Value = value;
        command.Auxiliary = auxiliary;
        machine.SendCommand(command);
        return machine.PendingMidiForTest();
    };
    Check(bytesOf(0x29, 0x00) == std::vector<std::uint8_t>({0xAD, 0x10, 0x29}), "a track without a request sends the default message");
    Check(bytesOf(0x29, 0x11) == std::vector<std::uint8_t>({0x9D, 0x29, 0x2D}), "a track with a set takes the status byte and the velocity of the set");
    Check(bytesOf(0x29, 0x10) == std::vector<std::uint8_t>({0x9E, 0x29, 0x7F}), "a track without a set has status 9E and velocity 7F");

    // The DSP's effects leave as a left and a right channel, hard panned, so that the effect return keeps its stereo width.
    Model2ScspMachine machine(std::vector<std::uint8_t>(0x80000, 0), std::vector<std::uint8_t>(0x1000, 0), config);
    machine.Initialize();
    const std::vector<LogicalChannel>& channels = machine.LogicalChannels();
    Check(channels.size() == Model2ScspMachine::kSlotCount + 2, "the board has the 32 slots and two DSP channels");
    if (channels.size() == Model2ScspMachine::kSlotCount + 2) {
        const LogicalChannel& left = channels[Model2ScspMachine::kDspLeftChannel];
        const LogicalChannel& right = channels[Model2ScspMachine::kDspRightChannel];
        Check(left.ChannelName == "DSP Left" && right.ChannelName == "DSP Right", "the DSP channels are named Left and Right");
        Check(left.Pan == -1.0f && right.Pan == 1.0f, "the DSP channels are hard panned to the left and to the right");
        Check(left.DefaultPan == -1.0f && right.DefaultPan == 1.0f, "the pan a reset returns to is the hard pan");
    }
}

void ScspWritesAfterTheDelayAddressTableAreIgnored() {
    std::vector<std::uint8_t> ram(0x80000, 0);
    const auto core = std::make_unique<ScspCore>(22579200, ScspMemory(&ram), [](auto...) {});
    // The offsets are in words.
    for (std::uint32_t entry = 0; entry < 32; ++entry) core->Write(0x780 / 2 + entry, static_cast<std::uint16_t>(0x100 + entry));
    for (std::uint32_t entry = 0; entry < 32; ++entry) core->Write(0x7C0 / 2 + entry, 0);
    bool kept = true;
    for (std::uint32_t entry = 0; entry < 32; ++entry) kept = kept && core->Read(0x780 / 2 + entry) == 0x100 + entry;
    Check(kept, "writes to 0x7C0-0x7FF leave the delay address table as it was set");
}

void ScspDspDoesNotPassTheWrittenMemsWordOnInTheSameStep() {
    std::vector<std::uint8_t> ram(0x80000, 0);
    ram[0x200] = 0x20;   // the delay memory word 0x100 is 0x2000
    const auto dsp = std::make_unique<ScspDsp>();
    dsp->Space = ScspMemory(&ram);
    dsp->Init();
    dsp->MADRS[0] = 0x100;
    dsp->MEMS[0] = 0x100000;
    dsp->COEF[0] = 0x4000;   // one half
    // Step 1: read the delay memory (MRD), a 16-bit word (NOFL), at the address as it is (TABLE).
    dsp->MPRO[1 * 4 + 2] = 0xA000;
    dsp->MPRO[1 * 4 + 3] = 0x8000;
    // Step 2: write that word to MEMS 0 (IWT) and multiply MEMS 0, the input, by the coefficient (XSEL, YSEL 1, ZERO).
    dsp->MPRO[2 * 4 + 1] = 0xA020;
    dsp->MPRO[2 * 4 + 2] = 0x0002;
    // Step 3: the product goes to effect output 0 (EWT).
    dsp->MPRO[3 * 4 + 2] = 0x1000;
    dsp->Start();
    dsp->Step();
    Check(dsp->EFREG[0] == 0x0800, "the step that writes a MEMS word still reads the value from before");
    Check(dsp->MEMS[0] == 0x200000, "the word read from the delay memory is in MEMS after the step");
}

void Model2ScspViaDefinitionXmlRealRomMatchesTheOriginal() {
    std::printf("Model2ScspViaDefinitionXmlRealRomMatchesTheOriginal\n");
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set - real-ROM bring-up not exercised\n");
        return;
    }
    const char* referenceEnv = GetEnvVar("CHIPESTRA_REFERENCE_DIR");
    // The games with a recording of the original, with the seconds of it that are compared (long enough to reach the first songs) and
    // how far the time of a write may drift from the original's per second. The later five poll the monitor register 0x408 in their
    // main loop, so the writes to it are not matched one to one, and the times of the registers the interrupt routines write (0x418, 0x41A,
    // 0x422) are not compared. Their windows end before the point where a voice is first allocated differently (which
    // voice is free depends on a few microseconds).
    struct Recorded { const char* game; double seconds; double driftPerSecond; bool pollsMonitor; };
    for (const Recorded recorded : {Recorded{"vf2", 6.0, 0.0006, false}, Recorded{"rchase2", 6.0, 0.0006, false}, Recorded{"srallyc", 19.5, 0.002, true},
                                    Recorded{"doa", 13.5, 0.002, true}, Recorded{"zerogun", 6.0, 0.002, true}, Recorded{"sgt24h", 15.5, 0.002, true},
                                    Recorded{"overrev", 22.0, 0.002, true}}) {
        const char* game = recorded.game;
        const auto xmlPath = FindDefinitionXml(std::string(game) + ".xml");
        Check(xmlPath.has_value(), "the game's XML is in the repository's xml folder (run from the repo root)");
        if (!xmlPath) continue;
        const std::string text = ReadWholeFile(*xmlPath);
        const XmlParseResult parsed = ParseGameDefinition(text);
        Check(parsed.Status == XmlParseStatus::Ok, "the game's XML parses");
        if (parsed.Status != XmlParseStatus::Ok) continue;
        const GameDefinition& definition = parsed.Definition;
        Check(definition.Machine == "SEGA_MODEL2" && definition.Variant == "MODEL2_SCSP", "the XML names SEGA_MODEL2 / MODEL2_SCSP");
        std::vector<RequiredResource> required;
        for (const RomResourceDefinition& rom : definition.Resources) {
            RequiredResource r;
            r.LogicalName = rom.Name;
            r.AcceptedNames = {rom.File};
            r.SizeBytes = rom.SizeBytes;
            r.Crc32 = rom.Crc32;
            r.Sha1 = rom.Sha1;
            // a file of the parent set names its own archive
            if (!rom.Archive.empty()) r.Archive = rom.Archive;
            else if (!definition.Archive.empty()) r.Archive = definition.Archive;
            required.push_back(std::move(r));
        }
        const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
        ResourceResolutionResult resolved = resolver.Resolve(required);
        Check(resolved.Ok, "every ROM of the XML resolves under CHIPESTRA_ROM_ROOT");
        if (!resolved.Ok) {
            for (const auto& f : resolved.Failures) std::printf("    resolve fail '%s' code %d (%s)\n", f.LogicalName.c_str(), static_cast<int>(f.Result), f.Detail.c_str());
            continue;
        }
        const std::string driverXml = ExtractDriverElement(text);
        resolved.Resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(driverXml.begin(), driverXml.end())));

        // A message sent right after warmup_ms is taken by the driver at once: the driver has finished its start-up
        // (a message that comes earlier waits for the end of it, which is heard as a delay before the song).
        {
            Model2ScspMachineInputs readyInputs = AssembleModel2ScspMachineInputs(resolved.Resources);
            const std::uint32_t warmupMilliseconds = readyInputs.driver.warmupMilliseconds;
            auto cold = std::make_unique<Model2ScspMachine>(std::move(readyInputs.program), std::move(readyInputs.samples), std::move(readyInputs.driver));
            std::uint32_t writes = 0;
            cold->SetScspWriteObserverForTest([&](std::uint64_t, std::uint32_t, std::uint16_t, std::uint16_t) { ++writes; });
            cold->Initialize();
            MusicCommand command;
            command.Kind = MusicCommandKind::Raw;
            command.Value = 1;
            cold->SendCommand(command);
            LogicalChannelSink readySink;
            double answeredAt = -1.0;
            for (int step = 0; step < 1000 && answeredAt < 0.0; ++step) {
                readySink.ClearAll();
                cold->Render(EmuDuration{kTicksPerSecond / 1000}, &readySink);   // 1 ms
                if (writes != 0) answeredAt = static_cast<double>(step + 1) / 1000.0;
            }
            std::printf("  %s: the driver writes to the SCSP %.0f ms after the message; warmup_ms is %u\n", game, answeredAt * 1000.0, warmupMilliseconds);
            Check(answeredAt > 0.0 && answeredAt <= 0.05, "the driver answers a message within 50 ms of warmup_ms (its start-up is over)");
        }

        if (referenceEnv == nullptr || referenceEnv[0] == '\0') {
            std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the SCSP writes are not compared with the original's\n");
            continue;
        }
        const std::filesystem::path folder = ReferenceFolder("model2", game, "real_game");
        std::error_code ec;
        if (!std::filesystem::exists(folder / "midi.txt", ec) || !std::filesystem::exists(folder / "scsp_writes.txt", ec)) {
            std::printf("  SKIP: %s has no recording\n", folder.string().c_str());
            continue;
        }
        const double kCompared = std::getenv("CHIPESTRA_SCSP_COMPARE_SECONDS") != nullptr ? std::atof(std::getenv("CHIPESTRA_SCSP_COMPARE_SECONDS")) : recorded.seconds;
        const auto midi = ReadMidiLog(folder / "midi.txt");
        const std::vector<ScspWrite> expected = ReadScspLog(folder / "scsp_writes.txt", kCompared);
        Check(!midi.empty() && !expected.empty(), "the recording has serial bytes and writes");

        Model2ScspMachineInputs inputs = AssembleModel2ScspMachineInputs(resolved.Resources);
        inputs.driver.warmupMilliseconds = 0;
        auto machine = std::make_unique<Model2ScspMachine>(std::move(inputs.program), std::move(inputs.samples), std::move(inputs.driver));
        std::vector<ScspWrite> actual;
        machine->SetScspWriteObserverForTest([&](std::uint64_t cycles, std::uint32_t offset, std::uint16_t data, std::uint16_t mask) {
            actual.push_back({static_cast<double>(cycles) / static_cast<double>(Model2ScspMachine::kCpuHz), offset, data, mask});
        });
        machine->Initialize();
        for (const auto& entry : midi) machine->QueueMidiByteAtForTest(static_cast<std::uint64_t>(entry.first * Model2ScspMachine::kCpuHz + 0.5), entry.second);
        LogicalChannelSink sink;
        RenderSeconds(*machine, sink, kCompared + 0.05);
        // The writes are compared register by register (the sequence of the values written to each register, with the time of each):
        // the original and this Machine take a timer interrupt of the sound 68000 within a few microseconds of each other, so a write of
        // the interrupt routine and a write of the main program that fall that close can come in the other order.
        std::map<std::uint32_t, std::vector<const ScspWrite*>> expectedBy, actualBy;
        for (const ScspWrite& w : expected) expectedBy[w.offset].push_back(&w);
        // the recording starts at the original's first video frame: a write made before it is not in the recording
        constexpr double kFirstFrame = 0.016;
        for (const ScspWrite& w : actual) if (w.seconds >= kFirstFrame) actualBy[w.offset].push_back(&w);
        std::size_t wrong = 0, missing = 0, firstWrongOffset = static_cast<std::size_t>(-1);
        std::map<std::uint32_t, std::size_t> wrongByRegister;
        double worstSkew = 0.0;
        for (const auto& entry : expectedBy) {
            const auto& made = actualBy[entry.first];
            if (recorded.pollsMonitor && entry.first == 0x408) continue;
            for (std::size_t i = 0; i < entry.second.size(); ++i) {
                if (i >= made.size()) { ++missing; continue; }
                // 0x422 (SCIRE) is the interrupt routines' acknowledge of the timers: which timer's routine comes first depends on a few
                // microseconds, so the order of its values is not compared.
                const bool same = entry.first == 0x422 || Effective(*entry.second[i]) == Effective(*made[i]);
                if (!same) {
                    ++wrongByRegister[entry.first];
                    if (wrong == 0) firstWrongOffset = entry.first;
                    if (wrong < 6) std::printf("    register %03X, write %zu: original %.6f %04X/%04X, made %.6f %04X/%04X\n", entry.first, i, entry.second[i]->seconds, entry.second[i]->data,
                                               entry.second[i]->mask, made[i]->seconds, made[i]->data, made[i]->mask);
                    ++wrong;
                }
                if (!(recorded.pollsMonitor && (entry.first == 0x418 || entry.first == 0x41A || entry.first == 0x422))) worstSkew = std::max(worstSkew, std::fabs(entry.second[i]->seconds - made[i]->seconds));
            }
        }
        std::printf("  %s: %zu recorded SCSP writes, %zu made, %zu values differ, %zu missing, worst time difference %.3f ms\n", game, expected.size(), actual.size(), wrong, missing,
                    worstSkew * 1000.0);
        if (firstWrongOffset != static_cast<std::size_t>(-1)) std::printf("    the first register with a different value: %03zX\n", firstWrongOffset);
        for (const auto& entry : wrongByRegister) std::printf("    register %03X: %zu values differ\n", entry.first, entry.second);
        if (std::getenv("CHIPESTRA_SCSP_TIMES") != nullptr) {
            for (std::uint32_t reg : {0x418u, 0x41Au}) {
                for (std::size_t i : {std::size_t{1}, std::size_t{100}, std::size_t{1000}, std::size_t{3000}, std::size_t{6000}, std::size_t{9000}, std::size_t{12000}, std::size_t{16000}, std::size_t{20000}}) {
                    if (i >= expectedBy[reg].size() || i >= actualBy[reg].size()) break;
                    std::printf("    %03X[%zu]: original %.7f  made %.7f  (%+.1f us)\n", reg, i, expectedBy[reg][i]->seconds, actualBy[reg][i]->seconds,
                                (actualBy[reg][i]->seconds - expectedBy[reg][i]->seconds) * 1.0e6);
                }
            }
        }
        Check(missing == 0, "the Machine makes every SCSP write the original made in that time");
        Check(wrong == 0, "the data of every SCSP write is the original's (register by register)");
        Check(worstSkew < 0.0005 + recorded.driftPerSecond * kCompared, "every write is as close to the original's time as the drift allowed for the game (the sound 68000 takes its timer interrupts a few cycles sooner or later)");
    }
}
