// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// SpaceHarrierMachine and SegaPcmDiscreteDeviceAdapter native tests. The synthetic tests use hand-written Z80
// programs and sample data. The real-ROM tests run only when CHIPESTRA_ROM_ROOT is set; the comparison with
// the recording of the original board also needs CHIPESTRA_REFERENCE_DIR (sharrier_arcade/real_game/attract.txt:
// the sound-latch reads, the Z80 RESET pulses and the YM2203 / SegaPCM writes of the original, with their times).

#include "../tests/definition_xml_locator.h"
#include "reference_paths.h"
#include "spaceharrier_machine_tests.h"

#include "default_machine_catalog.h"
#include "devices/sega/spaceharrier/spaceharrier_machine.h"
#include "devices/sega/spaceharrier/spaceharrier_rom_layout.h"
#include "devices/sound/segapcm/segapcm_discrete_device_adapter.h"
#include "machine_registry.h"
#include "mixer.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "chipestra_abi.h"
#include "xml_definition_parser.h"

#include <algorithm>
#include <chrono>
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
#include <thread>
#include <vector>

namespace {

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

void Emit(std::vector<std::uint8_t>& rom, std::size_t& at, std::initializer_list<std::uint8_t> bytes) {
    for (std::uint8_t b : bytes) rom[at++] = b;
}

// Synthetic sound program: writes through the RAM mirror, the YM2203 and the SegaPCM, then spins. The NMI
// handler reads the sound latch into RAM 0xC010.
std::vector<std::uint8_t> BuildSyntheticZ80Rom() {
    std::vector<std::uint8_t> rom(0x8000, 0x00);
    std::size_t at = 0;
    Emit(rom, at, {0x31, 0xFF, 0xC7});                          // LD SP,0xC7FF
    Emit(rom, at, {0x3E, 0x5A, 0x32, 0x00, 0xC8});              // LD A,5Ah ; LD (0xC800),A  (the mirror of 0xC000)
    Emit(rom, at, {0x3E, 0x27, 0x32, 0x00, 0xD0});              // YM address 0x27
    Emit(rom, at, {0x3E, 0x3F, 0x32, 0x01, 0xD0});              // YM data 0x3F
    Emit(rom, at, {0x3E, 0x7F, 0x32, 0x52, 0xE0});              // SegaPCM voice 2 left volume
    Emit(rom, at, {0x18, 0xFE});                                // JR $
    at = 0x66;
    Emit(rom, at, {0xDB, 0x40, 0x32, 0x10, 0xC0, 0xED, 0x45});  // IN A,(40h) ; LD (0xC010),A ; RETN
    return rom;
}

std::vector<std::uint8_t> BuildSyntheticPcmRom() {
    std::vector<std::uint8_t> rom(0x10000, 0x90);  // +16 as a signed sample
    return rom;
}

void RenderBlocks(SpaceHarrierMachine& machine, std::uint64_t frames) {
    for (std::uint64_t f = 0; f < frames; f += 256) machine.Render(EmuDuration{256}, nullptr);
}

std::optional<std::filesystem::path> FindSpaceHarrierDefinitionFile() { return FindDefinitionXml("sharrier_arcade.xml"); }

std::optional<std::string> ReadFileText(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

// Resolves sharrier_arcade.xml's resources under `romRoot` (the same lookup the application does).
bool ResolveRealRom(const std::filesystem::path& romRoot, GameDefinition& definition, ResourceResolutionResult& result) {
    const auto path = FindSpaceHarrierDefinitionFile();
    if (!path.has_value()) return false;
    const auto text = ReadFileText(*path);
    if (!text.has_value()) return false;
    const XmlParseResult parsed = ParseGameDefinition(*text);
    if (parsed.Status != XmlParseStatus::Ok) return false;
    definition = parsed.Definition;
    const ResourceResolver resolver{romRoot};
    result = resolver.Resolve(definition.BuildRequiredResources());
    return true;
}

std::unique_ptr<SpaceHarrierMachine> BuildRealMachine(std::uint64_t warmupFrames) {
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0') return nullptr;
    GameDefinition definition;
    ResourceResolutionResult result;
    if (!ResolveRealRom(std::filesystem::path(romRootEnv), definition, result) || !result.Ok) return nullptr;
    SpaceHarrierSoundRoms roms = AssembleSpaceHarrierSoundRoms(result.Resources);
    auto machine = std::make_unique<SpaceHarrierMachine>(std::move(roms.Z80Program), std::move(roms.SegaPcmSamples), warmupFrames);
    machine->Initialize();
    return machine;
}

constexpr double kZ80Hz = 4000000.0;

// ---- the application's own call order through the C ABI (Player -> NativeRuntimeSession) -------------------------
// SelectTrack on a playing track: chipestra_stop_playback, chipestra_send_command, chipestra_start_playback. The Machine
// is shared by every one of those calls and writes into ONE LogicalChannelSink that lives as long as the loaded game,
// so anything a Machine does at SendCommand() must keep working with that same sink.

bool WaitForFramesAbi(ChipestraHandle handle, std::uint64_t minFrames, int timeoutMs) {
    for (int waited = 0; waited <= timeoutMs; waited += 5) {
        ChipestraAudioOutputDiagnostics diagnostics{};
        if (chipestra_get_audio_output_diagnostics(handle, &diagnostics) == CHIPESTRA_OK && diagnostics.submitted_frame_count >= minFrames) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

std::uint64_t SubmittedFramesAbi(ChipestraHandle handle) {
    ChipestraAudioOutputDiagnostics diagnostics{};
    return chipestra_get_audio_output_diagnostics(handle, &diagnostics) == CHIPESTRA_OK ? diagnostics.submitted_frame_count : 0;
}

// True when the final mix shows sound within `seconds` of polling.
bool MasterSoundsAbi(ChipestraHandle handle, double seconds) {
    const int polls = static_cast<int>(seconds * 20.0);
    for (int i = 0; i < polls; ++i) {
        ChipestraMasterState state{};
        if (chipestra_get_master_state(handle, &state) == CHIPESTRA_OK && (state.peak_left > 0.0005f || state.peak_right > 0.0005f)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

// One step of the player: after it the pump must be running (frames keep growing) and the track must sound.
bool PlayTrackLikeThePlayer(ChipestraHandle handle, std::uint32_t command, bool playing, const char* what) {
    if (playing) {
        Check(chipestra_stop_playback(handle) == CHIPESTRA_OK, "chipestra_stop_playback before the next selection");
    }
    const ChipestraResult sent = chipestra_send_command(handle, /*kind=Raw*/ 2, command, 0);
    const ChipestraResult started = chipestra_start_playback(handle);
    const std::uint64_t before = SubmittedFramesAbi(handle);
    const bool pumping = WaitForFramesAbi(handle, before + Mixer::kBlockSizeFrames * 400, 5000);
    const bool sounds = MasterSoundsAbi(handle, 3.0);
    const bool stillPumping = WaitForFramesAbi(handle, SubmittedFramesAbi(handle) + Mixer::kBlockSizeFrames * 200, 5000);
    std::printf("    %s: command 0x%02X sent=%d started=%d pumping=%d sounds=%d\n", what, static_cast<unsigned>(command), static_cast<int>(sent),
                static_cast<int>(started), pumping ? 1 : 0, sounds ? 1 : 0);
    return sent == CHIPESTRA_OK && started == CHIPESTRA_OK && pumping && stillPumping && sounds;
}

// Loads `xmlName` through the C ABI as the application does and plays `commands` in the player's order.
void RunPlayerSequence(const char* xmlName, const std::vector<std::uint32_t>& commands, const char* label) {
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set - the C ABI sequence is not exercised\n");
        return;
    }
    const auto defPath = FindDefinitionXml(xmlName);
    const auto defText = defPath ? ReadFileText(*defPath) : std::nullopt;
    if (!defText) {
        std::printf("  SKIP: %s not found\n", xmlName);
        return;
    }
    ChipestraGameDefinitionHandle gameHandle = nullptr;
    char detail[256] = {0};
    if (chipestra_parse_game_definition(defText->c_str(), static_cast<std::uint32_t>(defText->size()), &gameHandle, detail, sizeof(detail)) != CHIPESTRA_OK) {
        Check(false, "the game definition parses through the C ABI");
        return;
    }
    ChipestraGameInfo gameInfo{};
    chipestra_game_definition_get_info(gameHandle, &gameInfo);
    std::vector<ChipestraRequiredResourceInfo> resources(gameInfo.resource_count);
    for (std::uint32_t i = 0; i < gameInfo.resource_count; ++i) {
        chipestra_game_definition_get_resource(gameHandle, i, &resources[i]);
        std::snprintf(resources[i].archive, sizeof(resources[i].archive), "%s", gameInfo.archive);
    }
    ChipestraResourceResolutionHandle resolutionHandle = nullptr;
    chipestra_resolve_resources(romRootEnv, resources.empty() ? nullptr : resources.data(), static_cast<std::uint32_t>(resources.size()), &resolutionHandle);
    ChipestraResolutionSummary summary{};
    if (resolutionHandle == nullptr || chipestra_resource_resolution_get_summary(resolutionHandle, &summary) != CHIPESTRA_OK || summary.ok == 0) {
        std::printf("  SKIP: the ROMs of %s are not available under CHIPESTRA_ROM_ROOT\n", xmlName);
        if (resolutionHandle != nullptr) chipestra_free_resource_resolution(resolutionHandle);
        chipestra_free_game_definition(gameHandle);
        return;
    }
    std::vector<ChipestraResolvedResource> resolved(summary.resolved_count);
    for (std::uint32_t i = 0; i < summary.resolved_count; ++i) chipestra_resource_resolution_get_resolved(resolutionHandle, i, &resolved[i]);
    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    const bool loaded = chipestra_load_machine(handle, gameInfo.machine_id, gameInfo.variant_id, resolved.data(), static_cast<std::uint32_t>(resolved.size())) == CHIPESTRA_OK;
    chipestra_free_resource_resolution(resolutionHandle);
    chipestra_free_game_definition(gameHandle);
    Check(loaded, label);
    if (loaded) {
        chipestra_select_null_output(handle);
        chipestra_start_audio_output(handle);
        bool allOk = true;
        bool playing = false;
        for (std::size_t i = 0; i < commands.size(); ++i) {
            const char* what = i == 0 ? "first track" : (commands[i] == commands[i - 1] ? "the same track again" : "the next track");
            allOk = PlayTrackLikeThePlayer(handle, commands[i], playing, what) && allOk;
            playing = true;
        }
        Check(allOk, "every track of the sequence (a switch, the same track again, more switches) starts, keeps the pump running and sounds");
        // stop, then select (the Stop button, then a track)
        chipestra_stop_playback(handle);
        const bool afterStop = PlayTrackLikeThePlayer(handle, commands.front(), false, "after Stop");
        Check(afterStop, "after Stop, selecting a track plays it");
        chipestra_stop_playback(handle);
    }
    chipestra_stop_audio_output(handle);
    chipestra_unload_machine(handle);
    chipestra_destroy_instance(handle);
}

std::vector<std::uint32_t> FirstSongCommands(const char* xmlName, std::size_t count) {
    std::vector<std::uint32_t> commands;
    const auto defPath = FindDefinitionXml(xmlName);
    const auto defText = defPath ? ReadFileText(*defPath) : std::nullopt;
    if (!defText) return commands;
    const XmlParseResult parsed = ParseGameDefinition(*defText);
    if (parsed.Status != XmlParseStatus::Ok) return commands;
    for (const TrackDefinition& track : parsed.Definition.Tracks) {
        if (track.IsControlCommand || track.IsWsg || track.IsEffect) continue;
        commands.push_back(static_cast<std::uint32_t>(std::strtoul(track.Command.c_str(), nullptr, 0)));
        if (commands.size() == count) break;
    }
    return commands;
}

}  // namespace

void SegaPcmDiscreteRegistersAndPlayback() {
    std::printf("SegaPcmDiscreteRegistersAndPlayback\n");
    SegaPcmDiscreteDeviceAdapter pcm(BuildSyntheticPcmRom());
    Check(SegaPcmDiscreteDeviceAdapter::kVoiceCount == 8, "discrete SegaPCM: 8 voices");
    Check(SegaPcmDiscreteDeviceAdapter::kOutputSampleRateHz == 62500, "discrete SegaPCM: output rate = clock / 64 = 62500Hz");
    Check(pcm.ReadRegister(0x42) == 0xFF && pcm.ReadRegister(0xC6) == 0xFF, "power-on: voice registers read 0xFF");

    // Voice 3: registers at 0x42/0x43/0x44/0x45/0x46/0x47 and 0xC4/0xC5/0xC6 plus (3 << 3).
    pcm.WriteRegister(0x42 + 0x18, 64);   // left volume
    pcm.WriteRegister(0x43 + 0x18, 32);   // right volume
    pcm.WriteRegister(0x46 + 0x18, 1);    // end address (compared with addr >> 16)
    pcm.WriteRegister(0x47 + 0x18, 0x80); // frequency: half a sample per output sample
    pcm.WriteRegister(0xC4 + 0x18, 0);
    pcm.WriteRegister(0xC5 + 0x18, 0);
    pcm.WriteRegister(0xC6 + 0x18, 0x02);  // enabled, loop disabled
    Check(pcm.ReadRegister(0x42 + 0x18) == 64 && pcm.ReadRegister(0x43 + 0x18) == 32, "voice 3 volumes read back");
    Check(pcm.ReadRegister(0x42) == 0xFF, "voice 0 is untouched by a voice 3 write");
    Check(pcm.VoiceVolumeLeft(3) == 64 && pcm.VoiceVolumeRight(3) == 32, "VoiceVolumeLeft/Right report the volume registers");

    std::vector<std::vector<float>> out(SegaPcmDiscreteDeviceAdapter::kVoiceCount);
    Check(pcm.Render(63, out) == 0, "Render of less than one output sample's clocks makes no sample");
    Check(pcm.Render(1, out) == 1, "the partial clocks carry over to the next call");
    pcm.Render(64ull * 700, out);
    std::size_t audible = 0;
    bool value = true;
    for (float s : out[3]) {
        if (s != 0.0f) {
            ++audible;
            value = value && std::fabs(s - 16.0f / 128.0f) < 1e-6f;
        }
    }
    // the fraction byte of the address stays at its power-on 0xFF (only bits 8-23 are written): (0x10000 - 0xFF) / 0x80 rounds up to 511 ticks
    Check(audible == 511, "voice 3 plays 511 output samples (address 0x0000FF to 0x10000 in steps of 0x80), then stops at its end address");
    Check(value, "the sample is the waveform normalized to [-1, 1] (+16 / 128), without the volume");
    Check((pcm.ReadRegister(0xC6 + 0x18) & 1) != 0, "the voice sets its disable bit at the end");
    bool others = false;
    for (std::uint32_t v = 0; v < SegaPcmDiscreteDeviceAdapter::kVoiceCount; ++v) {
        if (v == 3) continue;
        for (float s : out[v]) others = others || s != 0.0f;
    }
    Check(!others, "the other voices stay silent");
}

void SpaceHarrierMachineRegisteredInDefaultCatalog() {
    std::printf("SpaceHarrierMachineRegisteredInDefaultCatalog\n");
    const MachineDefinition* def = DefaultMachineRegistry().Find(MachineId("SEGA_SPACEHARRIER"));
    Check(def != nullptr, "catalog: SEGA_SPACEHARRIER is registered in the default MachineRegistry");
    if (def == nullptr) return;
    Check(def->Category == MachineCategory::Arcade, "catalog: SEGA_SPACEHARRIER Category == Arcade");
    Check(def->Manufacturer == "Sega", "catalog: SEGA_SPACEHARRIER Manufacturer == Sega");
    Check(def->DisplayName == "Space Harrier", "catalog: SEGA_SPACEHARRIER DisplayName == Space Harrier");
    Check(def->Variants.size() == 2 && def->Variants[0].Id == VariantId("SPACEHARRIER_BASE") && def->Variants[1].Id == VariantId("HANGON_BASE"),
          "catalog: the variants are SPACEHARRIER_BASE and HANGON_BASE");
    std::unique_ptr<IMachine> machine = DefaultMachineRegistry().Create(MachineId("SEGA_SPACEHARRIER"), VariantId("SPACEHARRIER_BASE"), MachineResources{});
    Check(machine != nullptr, "catalog: Create() builds a Machine even with no resources");
    if (!machine) return;
    machine->Initialize();
    const std::vector<LogicalChannel>& channels = machine->LogicalChannels();
    Check(channels.size() == 14, "catalog: 14 logical channels (3 FM + 3 SSG + 8 PCM)");
    Check(channels.size() == 14 && channels[0].DeviceName == "YM2203" && channels[6].DeviceName == "SegaPCM (TTL)",
          "catalog: the channels are the YM2203's, then the SegaPCM's");
}

void SpaceHarrierRomLayoutAssemblesTheImages() {
    std::printf("SpaceHarrierRomLayoutAssemblesTheImages\n");
    MachineResources resources;
    resources.Add(ResolvedResource("soundcpu0", std::vector<std::uint8_t>(0x4000, 0x11)));
    resources.Add(ResolvedResource("soundcpu1", std::vector<std::uint8_t>(0x4000, 0x22)));
    resources.Add(ResolvedResource("pcm1", std::vector<std::uint8_t>(0x8000, 0x33)));
    resources.Add(ResolvedResource("pcm2", std::vector<std::uint8_t>(0x8000, 0x44)));
    const SpaceHarrierSoundRoms roms = AssembleSpaceHarrierSoundRoms(resources);
    Check(roms.Z80Program.size() == 0x8000 && roms.Z80Program[0] == 0x11 && roms.Z80Program[0x3FFF] == 0x11 &&
              roms.Z80Program[0x4000] == 0x22 && roms.Z80Program[0x7FFF] == 0x22,
          "layout: soundcpu0 at 0x0000 and soundcpu1 at 0x4000 of the Z80's ROM window");
    Check(roms.SegaPcmSamples.size() == 0x10000 && roms.SegaPcmSamples[0] == 0x33 && roms.SegaPcmSamples[0x7FFF] == 0x33 &&
              roms.SegaPcmSamples[0x8000] == 0x44 && roms.SegaPcmSamples[0xFFFF] == 0x44,
          "layout: pcm1 at 0x0000 and pcm2 at 0x8000 of the sample region");
    const SpaceHarrierSoundRoms empty = AssembleSpaceHarrierSoundRoms(MachineResources{});
    Check(empty.Z80Program.size() == 0x8000 && empty.Z80Program[0] == 0xFF, "layout: an absent resource leaves its socket 0xFF");
}

void SpaceHarrierMachineSyntheticBusWiring() {
    std::printf("SpaceHarrierMachineSyntheticBusWiring\n");
    SpaceHarrierMachine machine(BuildSyntheticZ80Rom(), BuildSyntheticPcmRom(), 0);
    machine.Initialize();
    std::vector<SpaceHarrierMachine::BusEvent> events;
    machine.SetBusObserverForTest([&](const SpaceHarrierMachine::BusEvent& e) { events.push_back(e); });
    RenderBlocks(machine, 256 * 4);
    Check(machine.ReadMemoryForTest(0xC000) == 0x5A, "RAM: a write at 0xC800 lands in the 0xC000 byte (mirror)");
    bool ymAddress = false, ymData = false, pcmWrite = false;
    for (const auto& e : events) {
        ymAddress = ymAddress || (e.kind == SpaceHarrierMachine::BusEvent::Kind::YmAddress && e.value == 0x27);
        ymData = ymData || (e.kind == SpaceHarrierMachine::BusEvent::Kind::YmData && e.address == 0x27 && e.value == 0x3F);
        pcmWrite = pcmWrite || (e.kind == SpaceHarrierMachine::BusEvent::Kind::PcmWrite && e.address == 0x52 && e.value == 0x7F);
    }
    Check(ymAddress && ymData, "YM2203: the address and data writes at 0xD000 / 0xD001 reach the chip");
    Check(pcmWrite, "SegaPCM: a write at 0xE052 is seen as the register 0x52");
    Check(machine.SegaPcmForTest().ReadRegister(0x52) == 0x7F, "SegaPCM: the write reached voice 2's left volume");

    machine.SendLatchForTest(0x99);
    RenderBlocks(machine, 256 * 2);
    Check(machine.ReadMemoryForTest(0xC010) == 0x99, "the NMI handler reads the latched byte at I/O port 0x40");
    bool latchRead = false;
    for (const auto& e : events) latchRead = latchRead || (e.kind == SpaceHarrierMachine::BusEvent::Kind::LatchRead && e.value == 0x99);
    Check(latchRead, "the latch read is reported with its value");
}

void SpaceHarrierMachineSwitchRestartsFromPowerOn() {
    std::printf("SpaceHarrierMachineSwitchRestartsFromPowerOn\n");
    auto run = [](bool sendTwice) {
        SpaceHarrierMachine machine(BuildSyntheticZ80Rom(), BuildSyntheticPcmRom(), 0);
        machine.Initialize();
        MusicCommand c{};
        c.Kind = MusicCommandKind::Raw;
        c.Value = 0x11;
        if (sendTwice) {
            machine.SendCommand(c);
            RenderBlocks(machine, 256 * 8);
            c.Value = 0x22;  // a second command: the machine starts over, then latches it
        }
        machine.SendCommand(c);
        RenderBlocks(machine, 256 * 4);
        return std::make_pair(machine.ReadMemoryForTest(0xC010), machine.Z80CyclesForTest());
    };
    const auto once = run(false);
    const auto twice = run(true);
    Check(once.first == 0x11 && twice.first == 0x22, "each command reaches the driver's latch read");
    Check(twice.second == once.second, "the second command starts from power-on: the same cycles run after it as after the first");

    SpaceHarrierMachine machine(BuildSyntheticZ80Rom(), BuildSyntheticPcmRom(), 0);
    machine.Initialize();
    MusicCommand stop{};
    stop.Kind = MusicCommandKind::Raw;
    stop.Value = 0x00;
    machine.SendCommand(stop);
    RenderBlocks(machine, 256 * 4);
    Check(machine.ReadMemoryForTest(0xC010) == 0x00, "command 0x00 only restarts the machine (nothing is latched)");
}

// ---------------------------------------------------------------------------------------------------
// Real ROM (sharrier.zip). SKIPped without CHIPESTRA_ROM_ROOT.

void SpaceHarrierViaDefinitionXmlRealRomBringUp() {
    std::printf("SpaceHarrierViaDefinitionXmlRealRomBringUp\n");
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set - real-ROM bring-up not exercised\n");
        return;
    }
    GameDefinition definition;
    ResourceResolutionResult result;
    const bool parsed = ResolveRealRom(std::filesystem::path(romRootEnv), definition, result);
    Check(parsed, "xml bring-up: sharrier_arcade.xml is present and parses (run from the repo root)");
    if (!parsed) return;
    Check(result.Ok, "xml bring-up: every resource sharrier_arcade.xml declares resolves under CHIPESTRA_ROM_ROOT (archive=\"sharrier\")");
    if (!result.Ok) {
        for (const auto& f : result.Failures) {
            std::printf("    resolve fail '%s' code %d (%s)\n", f.LogicalName.c_str(), static_cast<int>(f.Result), f.Detail.c_str());
        }
        return;
    }
    Check(definition.Machine == "SEGA_SPACEHARRIER" && definition.Variant == "SPACEHARRIER_BASE", "xml bring-up: names SEGA_SPACEHARRIER / SPACEHARRIER_BASE");
    Check(definition.Id == "sharrier_arcade", "xml bring-up: the game id is sharrier_arcade (the 32X game keeps sharrier)");

    // How long the driver needs before it settles: the last write of the start-up code is followed by the
    // periodic YM2203 timer work. The boot warm-up must be well beyond it, so a command sent right after
    // Initialize() reaches a driver that is running its main loop.
    std::unique_ptr<SpaceHarrierMachine> machine = BuildRealMachine(0);
    Check(machine != nullptr, "xml bring-up: the machine is built from the resolved ROMs");
    if (!machine) return;
    std::uint64_t firstTimerCycle = 0;
    machine->SetBusObserverForTest([&](const SpaceHarrierMachine::BusEvent& e) {
        // the first timer reload of the main loop: YM register 0x27 written with 0x2A
        if (firstTimerCycle == 0 && e.kind == SpaceHarrierMachine::BusEvent::Kind::YmData && e.address == 0x27 && e.value == 0x2A) {
            firstTimerCycle = e.z80Cycle;
        }
    });
    RenderBlocks(*machine, 192000 / 2);
    Check(firstTimerCycle != 0, "xml bring-up: the driver reaches its main loop (the timer is started)");
    const double bootMs = static_cast<double>(firstTimerCycle) / kZ80Hz * 1000.0;
    const double warmupMs = static_cast<double>(SpaceHarrierMachine::kBootWarmupFrames) / 192.0;
    std::printf("    the driver starts its main loop %.1f ms after reset; the boot warm-up is %.1f ms\n", bootMs, warmupMs);
    Check(warmupMs > 3.0 * bootMs, "xml bring-up: the boot warm-up is more than 3 times the driver's start-up time");
}

void SpaceHarrierViaDefinitionXmlRealRomPlaysEverySong() {
    std::printf("SpaceHarrierViaDefinitionXmlRealRomPlaysEverySong\n");
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set - real-ROM playback not exercised\n");
        return;
    }
    GameDefinition definition;
    ResourceResolutionResult result;
    if (!ResolveRealRom(std::filesystem::path(romRootEnv), definition, result) || !result.Ok) {
        std::printf("  SKIP: sharrier_arcade.xml / its ROMs could not be resolved\n");
        return;
    }
    const SpaceHarrierSoundRoms roms = AssembleSpaceHarrierSoundRoms(result.Resources);
    std::size_t played = 0, silent = 0;
    for (const TrackDefinition& track : definition.Tracks) {
        if (track.IsControlCommand) continue;
        SpaceHarrierMachine machine(roms.Z80Program, roms.SegaPcmSamples);
        machine.Initialize();
        LogicalChannelSink sink;
        MusicCommand c{};
        c.Kind = MusicCommandKind::Raw;
        c.Value = static_cast<std::uint8_t>(std::strtoul(track.Command.c_str(), nullptr, 0));
        machine.SendCommand(c);
        float peak = 0.0f;
        for (std::uint64_t f = 0; f < 192000ull * 3; f += 256) {
            sink.ClearAll();
            machine.Render(EmuDuration{256}, &sink);
            for (const LogicalChannel& ch : machine.LogicalChannels()) {
                const LogicalChannelBuffer& buffer = sink.ChannelBuffer(ch.Id);
                for (std::size_t i = 0; i < buffer.Size(); ++i) peak = std::max(peak, std::fabs(buffer[i]));
            }
        }
        if (peak > 0.001f) {
            ++played;
        } else {
            ++silent;
            std::printf("    silent: %s (command %s)\n", track.Id.c_str(), track.Command.c_str());
        }
    }
    Check(played > 0 && silent == 0, "every track of sharrier_arcade.xml makes sound within 3 seconds");
}

void HangOnBoardRealRomWritesMatchTheOriginal() {
    std::printf("HangOnBoardRealRomWritesMatchTheOriginal\n");
    const char* romRootEnv = GetEnvVar("CHIPESTRA_ROM_ROOT");
    const char* referenceEnv = GetEnvVar("CHIPESTRA_REFERENCE_DIR");
    if (romRootEnv == nullptr || romRootEnv[0] == '\0' || referenceEnv == nullptr || referenceEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR are needed\n");
        return;
    }
    // The references hold the YM2203 ("Y register value") and SegaPCM ("P address value") writes of the original
    // boards after one command. Hang-On's two songs are compared write for write (their tempo comes from a timer
    // that the handler restarts); Enduro Racer's by the number of YM2203 writes in two seconds.
    struct Case {
        const char* game;
        const char* track;
        std::uint8_t command;
        std::size_t writes;
    };
    for (const Case& test : {Case{"hangon", "C81", 0x81, 3000}, Case{"hangon", "C90", 0x90, 3000},
                             Case{"enduror1", "C81", 0x81, 0}, Case{"enduror1", "C85", 0x85, 0}}) {
        const std::filesystem::path logPath =
            ReferenceFolder("sega_hangon", "", "real_game") / test.game / (std::string(test.track) + ".txt");
        std::ifstream log(logPath);
        if (!log) {
            std::printf("  SKIP: %s not found\n", logPath.string().c_str());
            return;
        }
        std::vector<std::string> original;
        std::vector<double> originalTimes;
        std::string line;
        while (std::getline(log, line)) {
            double t = 0;
            char kind = 0;
            unsigned a = 0, b = 0;
            if (std::sscanf(line.c_str(), "%lf %c %x %x", &t, &kind, &a, &b) != 4) continue;
            char text[16];
            std::snprintf(text, sizeof(text), "%c %02X %02X", kind, a, b);
            original.push_back(text);
            originalTimes.push_back(t);
        }
        Check(!original.empty(), "the recording of the original board is read");
        if (original.empty()) return;

        const auto xml = FindDefinitionXml((std::string(test.game) + ".xml").c_str());
        Check(xml.has_value(), "the game definition is found");
        if (!xml.has_value()) return;
        const XmlParseResult parsed = ParseGameDefinition(*ReadFileText(*xml));
        const ResourceResolver resolver{std::filesystem::path(romRootEnv)};
        const ResourceResolutionResult resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
        if (!resources.Ok) {
            std::printf("  SKIP: the ROMs of %s are not available\n", test.game);
            return;
        }
        SpaceHarrierSoundRoms roms = AssembleSpaceHarrierSoundRoms(resources.Resources);
        SpaceHarrierMachine machine(std::move(roms.Z80Program), std::move(roms.SegaPcmSamples));
        machine.SetRunSliceCycles(SpaceHarrierMachine::kTimerRunSliceCycles);
        machine.Initialize();

        std::vector<std::string> played;
        std::vector<double> playedTimes;
        bool started = false;
        machine.SetBusObserverForTest([&](const SpaceHarrierMachine::BusEvent& e) {
            using Kind = SpaceHarrierMachine::BusEvent::Kind;
            if (e.kind == Kind::LatchRead && e.value == test.command) started = true;
            if (!started || (e.kind != Kind::YmData && e.kind != Kind::PcmWrite)) return;
            char text[16];
            std::snprintf(text, sizeof(text), "%c %02X %02X", e.kind == Kind::YmData ? 'Y' : 'P', e.address, e.value);
            played.push_back(text);
            playedTimes.push_back(static_cast<double>(e.z80Cycle) / kZ80Hz);
        });
        MusicCommand command{};
        command.Kind = MusicCommandKind::Raw;
        command.Value = test.command;
        machine.SendCommand(command);
        RenderBlocks(machine, 192000 * 4);

        if (test.writes != 0) {
            const bool enough = original.size() >= test.writes && played.size() >= test.writes;
            Check(enough, "both boards write enough to be compared");
            if (!enough) continue;
            Check(std::equal(original.begin(), original.begin() + test.writes, played.begin()),
                  "the first writes after the command are the original's, in the same order");
            const double ratio = (playedTimes[test.writes - 1] - playedTimes[0]) /
                                 (originalTimes[test.writes - 1] - originalTimes[0]);
            Check(ratio > 0.99 && ratio < 1.01, "and they take as long as on the original board");
        } else {
            auto inTwoSeconds = [](const std::vector<std::string>& w, const std::vector<double>& t) {
                std::size_t n = 0;
                for (std::size_t i = 0; i < w.size() && t[i] - t[0] < 2.0; ++i) n += w[i][0] == 'Y';
                return static_cast<double>(n);
            };
            const double ratio = inTwoSeconds(played, playedTimes) / inTwoSeconds(original, originalTimes);
            Check(ratio > 0.97 && ratio < 1.03, "the music runs at the original's pace");
        }
    }
}

void SpaceHarrierReplayMatchesTheOriginalBoard() {
    std::printf("SpaceHarrierReplayMatchesTheOriginalBoard\n");
    const char* referenceEnv = GetEnvVar("CHIPESTRA_REFERENCE_DIR");
    if (referenceEnv == nullptr || referenceEnv[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_REFERENCE_DIR is not set - the writes are not compared with the original's\n");
        return;
    }
    const std::filesystem::path logPath = ReferenceFolder("sharrier_arcade", "", "real_game") / "attract.txt";
    std::error_code ec;
    if (!std::filesystem::exists(logPath, ec)) {
        std::printf("  SKIP: %s not found\n", logPath.string().c_str());
        return;
    }
    // Replays the original board's sound-latch reads and Z80 RESET pulses (in the recording's time), and compares
    // the YM2203 and SegaPCM writes with the recording's: the same values in the same order, at nearly the same times.
    // The first 42 seconds contain the game's start-up, a Z80 reset and the commands 81, E7, AD, CE, 81 ...
    constexpr double kEnd = 42.5;
    struct Item {
        double t;
        std::uint8_t v;
        bool reset;
    };
    struct Ev {
        char kind;  // 'y' ym, 'p' pcm
        unsigned a, b;
        double t;
    };
    std::vector<Item> items;
    std::vector<Ev> recorded;
    double firstPcm = -1.0;
    std::ifstream log(logPath);
    std::string line;
    while (std::getline(log, line)) {
        double t = 0;
        unsigned a = 0, b = 0;
        char kind[16] = {};
        if (std::sscanf(line.c_str(), "latch %lf %x", &t, &a) == 2) {
            if (t <= kEnd) items.push_back({t, static_cast<std::uint8_t>(a), false});
        } else if (std::sscanf(line.c_str(), "ppi %lf %u %x", &t, &a, &b) == 3) {
            if (a == 1 && (b & 0x20) == 0 && t <= kEnd) items.push_back({t, 0, true});
        } else if (std::sscanf(line.c_str(), "%15s %lf %x %x", kind, &t, &a, &b) == 4 && t <= kEnd) {
            if (kind[0] == 'y') recorded.push_back({'y', a, b, t});
            if (kind[0] == 'p') {
                if (firstPcm < 0) firstPcm = t;
                recorded.push_back({'p', a, b, t});
            }
        }
    }
    Check(!recorded.empty() && firstPcm > 0, "the recording is read");
    if (recorded.empty()) return;

    auto advance = [](SpaceHarrierMachine& m, std::uint64_t target) {
        for (;;) {
            const std::uint64_t cur = m.Z80CyclesForTest();
            if (cur + 21 >= target) break;
            m.Render(EmuDuration{std::min<std::uint64_t>(256, (target - cur) / 21)}, nullptr);
        }
    };
    std::unique_ptr<SpaceHarrierMachine> machine = BuildRealMachine(0);
    if (!machine) {
        std::printf("  SKIP: the real ROMs are not available (CHIPESTRA_ROM_ROOT)\n");
        return;
    }
    // The time bases are lined up on the first SegaPCM write (the start-up code clears the chip's registers).
    std::vector<Ev> played;
    double offset = 0.0;
    bool offsetKnown = false;
    machine->SetBusObserverForTest([&](const SpaceHarrierMachine::BusEvent& e) {
        const double t = static_cast<double>(e.z80Cycle) / kZ80Hz;
        if (e.kind == SpaceHarrierMachine::BusEvent::Kind::PcmWrite) {
            if (!offsetKnown) {
                offset = firstPcm - t;
                offsetKnown = true;
            }
            played.push_back({'p', e.address, e.value, t + offset});
        } else if (e.kind == SpaceHarrierMachine::BusEvent::Kind::YmAddress) {
            played.push_back({'y', 0, e.value, t + offset});
        } else if (e.kind == SpaceHarrierMachine::BusEvent::Kind::YmData) {
            played.push_back({'y', 1, e.value, t + offset});
        }
    });
    // advance to the first write once so that `offset` is known before any command time is converted
    advance(*machine, static_cast<std::uint64_t>(0.05 * kZ80Hz));
    Check(offsetKnown, "the machine's start-up code writes the SegaPCM registers");
    if (!offsetKnown) return;
    for (const Item& item : items) {
        const double cycle = (item.t - offset) * kZ80Hz - 40.0;
        if (cycle < 0) continue;
        advance(*machine, static_cast<std::uint64_t>(cycle));
        if (item.reset) {
            machine->ResetZ80ForTest();
        } else {
            machine->SendLatchForTest(item.v);
        }
    }
    advance(*machine, static_cast<std::uint64_t>((kEnd - offset) * kZ80Hz));

    // The recording's reads at the very end of the window depend on the exact moment a command arrives inside the
    // driver's timer tick (a difference of a hundred microseconds moves it to the next tick), so the last stretch
    // is not compared.
    const std::size_t n = std::min(recorded.size(), played.size());
    std::size_t firstMismatch = n;
    double worst = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        if (recorded[i].kind != played[i].kind || recorded[i].a != played[i].a || recorded[i].b != played[i].b) {
            firstMismatch = i;
            break;
        }
        worst = std::max(worst, std::fabs(recorded[i].t - played[i].t));
    }
    std::printf("    %zu events recorded, %zu played; the first difference is at event %zu (%.3f s)\n", recorded.size(), played.size(),
                firstMismatch, firstMismatch < n ? recorded[firstMismatch].t : kEnd);
    Check(firstMismatch >= 103000, "the writes of the first 42.5 seconds (start-up, a Z80 reset, the game's own commands) match the original's in value and order");
    Check(worst < 0.0005, "the times of the matching writes agree within 0.5 milliseconds");
}

void SpaceHarrierSongSwitchThroughTheCAbiKeepsPlaying() {
    std::printf("SpaceHarrierSongSwitchThroughTheCAbiKeepsPlaying\n");
    std::vector<std::uint32_t> commands = FirstSongCommands("sharrier_arcade.xml", 3);
    if (commands.size() < 3) {
        std::printf("  SKIP: sharrier_arcade.xml not found\n");
        return;
    }
    // song 1, song 2, song 2 again, song 3, song 1: a switch, a re-selection and a few more switches
    RunPlayerSequence("sharrier_arcade.xml", {commands[0], commands[1], commands[1], commands[2], commands[0]},
                      "the Space Harrier machine loads through the C ABI");
}

void SfSongSwitchThroughTheCAbiKeepsPlaying() {
    std::printf("SfSongSwitchThroughTheCAbiKeepsPlaying\n");
    std::vector<std::uint32_t> commands = FirstSongCommands("sf.xml", 3);
    if (commands.size() < 3) {
        std::printf("  SKIP: sf.xml not found\n");
        return;
    }
    RunPlayerSequence("sf.xml", {commands[0], commands[1], commands[1], commands[2], commands[0]},
                      "the Street Fighter machine loads through the C ABI");
}
