// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Tests of the Model 3 sound board: the machine's definition and, with the real ROMs and the recording of the original, the register
// writes of the sound 68000.
#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "model3_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/nintendo/nes/nes_driver_config.h"
#include "devices/sega/model1/model1_machine.h"
#include "devices/sega/model3/model3_machine.h"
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
#include <map>
#include <memory>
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

// Lines of "<seconds> R <offset> <data>": the sound 68000's reads of the MIDI input register.
std::vector<std::pair<double, std::uint8_t>> ReadMidiLog(const std::filesystem::path& path) {
    std::vector<std::pair<double, std::uint8_t>> bytes;
    std::ifstream in(path);
    double seconds = 0.0;
    std::string kind, offset, hex;
    while (in >> seconds >> kind >> offset >> hex) bytes.emplace_back(seconds, static_cast<std::uint8_t>(std::stoul(hex, nullptr, 16) & 0xFF));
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

std::uint32_t Effective(const ScspWrite& w) { return static_cast<std::uint32_t>(w.data & w.mask); }

}  // namespace

void Model3DigitalSoundBoardsStartTheirMusicSoonAfterTheRequest() {
    std::printf("Model3DigitalSoundBoardsStartTheirMusicSoonAfterTheRequest\n");
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set - real-ROM bring-up not exercised\n");
        return;
    }
    for (const char* game : {"scud", "daytona2", "srally2"}) {
        const auto xmlPath = FindDefinitionXml(std::string(game) + ".xml");
        Check(xmlPath.has_value(), "the game's XML is in the repository's xml folder (run from the repo root)");
        if (!xmlPath) continue;
        const std::string text = ReadWholeFile(*xmlPath);
        const XmlParseResult parsed = ParseGameDefinition(text);
        Check(parsed.Status == XmlParseStatus::Ok, "the game's XML parses");
        if (parsed.Status != XmlParseStatus::Ok) continue;
        const GameDefinition& definition = parsed.Definition;
        std::vector<RequiredResource> required;
        for (const RomResourceDefinition& rom : definition.Resources) {
            RequiredResource r;
            r.LogicalName = rom.Name;
            r.AcceptedNames = {rom.File};
            r.SizeBytes = rom.SizeBytes;
            r.Crc32 = rom.Crc32;
            r.Sha1 = rom.Sha1;
            if (!definition.Archive.empty()) r.Archive = definition.Archive;
            required.push_back(std::move(r));
        }
        const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
        ResourceResolutionResult resolved = resolver.Resolve(required);
        Check(resolved.Ok, "every ROM of the XML resolves under CHIPESTRA_ROM_ROOT");
        if (!resolved.Ok) continue;
        const std::string driverXml = ExtractDriverElementXml(text);
        resolved.Resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(driverXml.begin(), driverXml.end())));
        const Model3Dsb dsbKind = definition.Variant == "MODEL3_DSB1" ? Model3Dsb::Z80 : Model3Dsb::M68k;
        Model3MachineInputs inputs = AssembleModel3MachineInputs(resolved.Resources, dsbKind);
        Model3Machine machine(std::move(inputs.program), std::move(inputs.samples), std::move(inputs.driver), dsbKind, std::move(inputs.dsbProgram), std::move(inputs.mpegRom));
        machine.Initialize();
        machine.Reset();
        Check(machine.DsbForTest() != nullptr && !machine.DsbForTest()->Playing(), "the digital sound board is silent before the first request");
        MusicCommand command;
        command.Kind = MusicCommandKind::Raw;
        command.Value = 0x01;
        command.Auxiliary = 0x01;
        machine.SendCommand(command);
        LogicalChannelSink sink;
        RenderSeconds(machine, sink, 0.4);
        Check(machine.DsbForTest() != nullptr && machine.DsbForTest()->Playing(), "the digital sound board plays within 0.4 s of the first request after the warmup");
        if (std::string_view(game) == "srally2") {
            // The first song of Sega Rally 2 carries two different programs in the left and right channels of its stream; the firmware's
            // gains send the left one to both outputs, so the two output channels are the same and not silent.
            double sumLeft = 0.0, sumRight = 0.0, sumDifference = 0.0;
            for (int block = 0; block < 400; ++block) {
                sink.ClearAll();
                machine.Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
                const LogicalChannelBuffer& left = sink.ChannelBuffer(Model3Machine::kMpegBase);
                const LogicalChannelBuffer& right = sink.ChannelBuffer(Model3Machine::kMpegBase + 1);
                for (std::size_t i = 0; i < left.Size() && i < right.Size(); ++i) {
                    sumLeft += static_cast<double>(left[i]) * left[i];
                    sumRight += static_cast<double>(right[i]) * right[i];
                    sumDifference += static_cast<double>(left[i] - right[i]) * (left[i] - right[i]);
                }
            }
            Check(sumLeft > 0.01 && sumRight > 0.01, "the first song of Sega Rally 2 is audible on both outputs");
            Check(sumDifference < 1.0e-6 * (sumLeft + sumRight), "the first song of Sega Rally 2 is the same on both outputs");

            // The ninth song is 31 s long. The firmware writes a start address while it plays; the stream goes back to it at its end,
            // so the song is still playing, and audible, between 36 s and 40 s.
            machine.Reset();
            command.Value = 0x09;
            command.Auxiliary = 0x09;
            machine.SendCommand(command);
            RenderSeconds(machine, sink, 36.0);
            Check(machine.DsbForTest()->Playing(), "the ninth song of Sega Rally 2 goes back to its loop start at its end and keeps playing");
            double loopEnergy = 0.0;
            for (int block = 0; block < 3000; ++block) {
                sink.ClearAll();
                machine.Render(EmuDuration{Mixer::kBlockSizeFrames}, &sink);
                const LogicalChannelBuffer& left = sink.ChannelBuffer(Model3Machine::kMpegBase);
                for (std::size_t i = 0; i < left.Size(); ++i) loopEnergy += static_cast<double>(left[i]) * left[i];
            }
            Check(loopEnergy > 0.01, "the looped part of the ninth song of Sega Rally 2 is audible");
        }
    }
}

// The two output channels of a digital sound board are wired to one side each: they start left and right and their default
// Pan (what ALL RESET returns to) is the same.
void Model3MpegChannelsKeepTheirSides() {
    std::printf("Model3MpegChannelsKeepTheirSides\n");
    Model1DriverConfig config;
    std::string error;
    Check(ParseModel1DriverConfig("<driver midi=\"A0 10 $S\" requests=\"1\" warmup_ms=\"0\"/>", config, &error), "the driver parses");
    for (const Model3Dsb kind : {Model3Dsb::Z80, Model3Dsb::M68k}) {
        Model3Machine machine(std::vector<std::uint8_t>(0x80000, 0), std::vector<std::uint8_t>(0x1000, 0), config, kind, std::vector<std::uint8_t>(0x20000, 0), std::vector<std::uint8_t>(0x1000, 0));
        machine.Initialize();
        std::size_t found = 0;
        for (const LogicalChannel& channel : machine.LogicalChannels()) {
            if (channel.ChannelName != "Left" && channel.ChannelName != "Right") continue;
            if (channel.DeviceName != "DSB1" && channel.DeviceName != "DSB2") continue;
            ++found;
            const float expected = channel.ChannelName == "Left" ? -1.0f : 1.0f;
            Check(channel.Pan == expected && channel.DefaultPan == expected, "an output channel of the sound board starts on its own side, and that is its default Pan");
        }
        Check(found == 2, "the sound board has a left and a right output channel");
    }
}

void Model3MachineIsRegisteredAndBuildsTheMessageOfATrack() {
    std::printf("Model3MachineIsRegisteredAndBuildsTheMessageOfATrack\n");
    const MachineDefinition* definition = DefaultMachineRegistry().Find(MachineId("SEGA_MODEL3"));
    Check(definition != nullptr, "SEGA_MODEL3 is registered");
    if (definition == nullptr) return;
    int found = 0;
    for (const MachineVariant& variant : definition->Variants) {
        const std::string id = variant.Id.Value();
        if (id == "MODEL3_SCSP" || id == "MODEL3_DSB1" || id == "MODEL3_DSB2") ++found;
    }
    Check(found == 3, "SEGA_MODEL3 has the variants MODEL3_SCSP, MODEL3_DSB1 and MODEL3_DSB2");

    Model1DriverConfig config;
    std::string error;
    Check(ParseModel1DriverConfig("<driver midi=\"A0 10 $S\" midi1=\"A0 21 $S\" requests=\"1\" warmup_ms=\"0\"/>", config, &error), "the driver parses");
    auto bytesOf = [&](std::uint8_t value, std::uint8_t auxiliary) {
        Model3Machine machine(std::vector<std::uint8_t>(0x80000, 0), std::vector<std::uint8_t>(0x1000, 0), config, Model3Dsb::None, {}, {});
        machine.Initialize();
        MusicCommand command;
        command.Kind = MusicCommandKind::Raw;
        command.Value = value;
        command.Auxiliary = auxiliary;
        machine.SendCommand(command);
        return machine.PendingMidiForTest();
    };
    Check(bytesOf(0x1B, 0x00) == std::vector<std::uint8_t>({0xA0, 0x10, 0x1B}), "a track without a request sends the default message");
    Check(bytesOf(0x01, 0x10) == std::vector<std::uint8_t>({0xA0, 0x21, 0x01}), "a track with a request sends that message");

    // Each chip's DSP leaves as a left and a right channel, hard panned, so that the effect return keeps its stereo width.
    Model3Machine machine(std::vector<std::uint8_t>(0x80000, 0), std::vector<std::uint8_t>(0x1000, 0), config, Model3Dsb::None, {}, {});
    machine.Initialize();
    const std::vector<LogicalChannel>& channels = machine.LogicalChannels();
    Check(channels.size() == Model3Machine::kMpegBase, "without a digital sound board the channels are the 64 slots and four DSP channels");
    if (channels.size() == Model3Machine::kMpegBase) {
        bool paired = true;
        for (std::uint32_t chip = 0; chip < Model3Machine::kScspCount; ++chip) {
            const LogicalChannel& left = channels[Model3Machine::kDspBase + chip * 2];
            const LogicalChannel& right = channels[Model3Machine::kDspBase + chip * 2 + 1];
            paired = paired && left.ChannelName == "DSP Left" && right.ChannelName == "DSP Right" && left.DeviceName == right.DeviceName &&
                     left.Pan == -1.0f && right.Pan == 1.0f && left.DefaultPan == -1.0f && right.DefaultPan == 1.0f;
        }
        Check(paired, "each chip's DSP is a hard-panned left and right pair");
    }
}

void Model3ViaDefinitionXmlRealRomMatchesTheOriginal() {
    std::printf("Model3ViaDefinitionXmlRealRomMatchesTheOriginal\n");
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set - real-ROM bring-up not exercised\n");
        return;
    }
    const char* referenceEnv = GetEnvVar("CHIPESTRA_REFERENCE_DIR");
    for (const char* game : {"vf3"}) {
        const auto xmlPath = FindDefinitionXml(std::string(game) + ".xml");
        Check(xmlPath.has_value(), "the game's XML is in the repository's xml folder (run from the repo root)");
        if (!xmlPath) continue;
        const std::string text = ReadWholeFile(*xmlPath);
        const XmlParseResult parsed = ParseGameDefinition(text);
        Check(parsed.Status == XmlParseStatus::Ok, "the game's XML parses");
        if (parsed.Status != XmlParseStatus::Ok) continue;
        const GameDefinition& definition = parsed.Definition;
        Check(definition.Machine == "SEGA_MODEL3", "the XML names SEGA_MODEL3");
        std::vector<RequiredResource> required;
        for (const RomResourceDefinition& rom : definition.Resources) {
            RequiredResource r;
            r.LogicalName = rom.Name;
            r.AcceptedNames = {rom.File};
            r.SizeBytes = rom.SizeBytes;
            r.Crc32 = rom.Crc32;
            r.Sha1 = rom.Sha1;
            if (!definition.Archive.empty()) r.Archive = definition.Archive;
            required.push_back(std::move(r));
        }
        const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
        ResourceResolutionResult resolved = resolver.Resolve(required);
        Check(resolved.Ok, "every ROM of the XML resolves under CHIPESTRA_ROM_ROOT");
        if (!resolved.Ok) continue;
        const std::string driverXml = ExtractDriverElementXml(text);
        resolved.Resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(driverXml.begin(), driverXml.end())));
        const Model3Dsb dsbKind = definition.Variant == "MODEL3_DSB1" ? Model3Dsb::Z80 : definition.Variant == "MODEL3_DSB2" ? Model3Dsb::M68k : Model3Dsb::None;

        if (referenceEnv == nullptr || referenceEnv[0] == '\0') {
            std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the SCSP writes are not compared with the original's\n");
            continue;
        }
        const std::filesystem::path folder = ReferenceFolder("model3", game, "real_game");
        std::error_code ec;
        if (!std::filesystem::exists(folder / "midi_raw.txt", ec) || !std::filesystem::exists(folder / "scsp_writes.txt", ec)) {
            std::printf("  SKIP: %s has no recording\n", folder.string().c_str());
            continue;
        }
        const double kCompared = std::getenv("CHIPESTRA_SCSP_COMPARE_SECONDS") != nullptr ? std::atof(std::getenv("CHIPESTRA_SCSP_COMPARE_SECONDS")) : 28.0;
        const auto midi = ReadMidiLog(folder / "midi_raw.txt");
        const std::vector<ScspWrite> expected = ReadScspLog(folder / "scsp_writes.txt", kCompared);
        Check(!midi.empty() && !expected.empty(), "the recording has serial bytes and writes");

        Model3MachineInputs inputs = AssembleModel3MachineInputs(resolved.Resources, dsbKind);
        inputs.driver.warmupMilliseconds = 0;
        auto machine = std::make_unique<Model3Machine>(std::move(inputs.program), std::move(inputs.samples), std::move(inputs.driver), dsbKind,
                                                       std::move(inputs.dsbProgram), std::move(inputs.mpegRom));
        std::vector<ScspWrite> actual;
        machine->SetScspWriteObserverForTest([&](std::uint32_t chip, std::uint64_t cycles, std::uint32_t offset, std::uint16_t data, std::uint16_t mask) {
            if (chip == 0) actual.push_back({static_cast<double>(cycles) / static_cast<double>(Model3Machine::kCpuHz), offset, data, mask});
        });
        machine->Initialize();
        // The recording has the times at which the sound 68000 read each byte; the byte reached the chip a little earlier.
        const double kReadLatency = std::getenv("CHIPESTRA_MIDI_LATENCY") != nullptr ? std::atof(std::getenv("CHIPESTRA_MIDI_LATENCY")) : 0.0007;
        for (const auto& entry : midi) {
            if (entry.first > kCompared) break;
            machine->QueueMidiByteAtForTest(static_cast<std::uint64_t>(std::max(0.0, entry.first - kReadLatency) * Model3Machine::kCpuHz + 0.5), entry.second);
        }
        LogicalChannelSink sink;
        RenderSeconds(*machine, sink, kCompared + 0.05);
        if (const char* dump = std::getenv("CHIPESTRA_SCSP_DUMP"); dump != nullptr) {
            std::ofstream out(dump);
            for (const ScspWrite& w : actual) out << w.seconds << " " << std::hex << w.offset << " " << w.data << " " << w.mask << std::dec << '\n';
        }
        std::map<std::uint32_t, std::vector<const ScspWrite*>> expectedBy, actualBy;
        // The interrupt registers (0x400 the enable, 0x41A the timer B reload, 0x422 the acknowledge) are left out: the original runs the
        // timer B routine a second time, a few hundred microseconds after the first, now and then (the routine writes the same values
        // again and changes nothing else), and its first 0x400 writes fall on the boot-time reads of the recording.
        auto compared = [](const ScspWrite& w) { return w.offset != 0x400 && w.offset != 0x41A && w.offset != 0x422; };
        for (const ScspWrite& w : expected) if (compared(w)) expectedBy[w.offset].push_back(&w);
        for (const ScspWrite& w : actual) if (compared(w)) actualBy[w.offset].push_back(&w);
        std::size_t wrong = 0, missing = 0;
        std::map<std::uint32_t, std::size_t> wrongByRegister;
        double worstSkew = 0.0;
        for (const auto& entry : expectedBy) {
            const auto& made = actualBy[entry.first];
            for (std::size_t i = 0; i < entry.second.size(); ++i) {
                if (i >= made.size()) { ++missing; if (missing <= 3) std::printf("    missing: register %03X write %zu at %.6f\n", entry.first, i, entry.second[i]->seconds); continue; }
                const bool same = Effective(*entry.second[i]) == Effective(*made[i]);
                if (!same) {
                    ++wrongByRegister[entry.first];
                    if (wrong < 6) std::printf("    register %03X, write %zu: original %.6f %04X/%04X, made %.6f %04X/%04X\n", entry.first, i, entry.second[i]->seconds, entry.second[i]->data,
                                               entry.second[i]->mask, made[i]->seconds, made[i]->data, made[i]->mask);
                    ++wrong;
                }
                worstSkew = std::max(worstSkew, std::fabs(entry.second[i]->seconds - made[i]->seconds));
            }
        }
        std::printf("  %s: %zu recorded SCSP writes, %zu made, %zu values differ, %zu missing, worst time difference %.3f ms\n", game, expected.size(), actual.size(), wrong, missing,
                    worstSkew * 1000.0);
        for (const auto& entry : wrongByRegister) std::printf("    register %03X: %zu values differ\n", entry.first, entry.second);
        Check(missing == 0, "the Machine makes every SCSP write the original made in that time");
        Check(wrong == 0, "the data of every SCSP write is the original's (register by register)");
    }
}
