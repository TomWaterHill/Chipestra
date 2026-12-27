// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// The application keeps one LogicalChannelSink for a loaded game and, for each track, calls
// chipestra_stop_playback, chipestra_send_command and chipestra_start_playback. This test runs that order (and a
// machine reset) for one game of every Machine variant. It needs CHIPESTRA_ROM_ROOT and skips the games whose
// ROMs are not there.

#include "../tests/definition_xml_locator.h"
#include "player_switch_tests.h"

#include "audio_output.h"
#include "chipestra_test_hooks.h"
#include "mixer.h"
#include "test_support.h"
#include "chipestra_abi.h"
#include "xml_definition_parser.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#endif

namespace {

const char* RomRoot() {
#if defined(_MSC_VER)
    static std::string value;
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, "CHIPESTRA_ROM_ROOT") != 0 || buffer == nullptr) return nullptr;
    value = buffer;
    std::free(buffer);
    return value.c_str();
#else
    return std::getenv("CHIPESTRA_ROM_ROOT");
#endif
}

std::optional<std::string> ReadText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::uint64_t SubmittedFrames(ChipestraHandle handle) {
    ChipestraAudioOutputDiagnostics diagnostics{};
    return chipestra_get_audio_output_diagnostics(handle, &diagnostics) == CHIPESTRA_OK ? diagnostics.submitted_frame_count : 0;
}

bool FramesKeepGrowing(ChipestraHandle handle, std::uint64_t blocks, int timeoutMs) {
    const std::uint64_t target = SubmittedFrames(handle) + Mixer::kBlockSizeFrames * blocks;
    for (int waited = 0; waited <= timeoutMs; waited += 5) {
        if (SubmittedFrames(handle) >= target) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

struct Pick {
    std::filesystem::path Xml;
    int RegionIndex = 0;  // which of the consoles of a game that lists several (region="usa|europe")
    std::vector<std::pair<std::uint8_t, std::uint8_t>> Commands;  // kind, value
};

// A track a player would select by itself: not a control, effect or WSG entry, and a command that fits a byte.
std::vector<std::pair<std::uint8_t, std::uint8_t>> SelectableCommands(const GameDefinition& definition) {
    std::vector<std::pair<std::uint8_t, std::uint8_t>> commands;
    for (const TrackDefinition& track : definition.Tracks) {
        if (track.IsControlCommand || track.IsWsg || track.IsEffect) continue;
        const unsigned long value = std::strtoul(track.Command.c_str(), nullptr, 0);
        if (value > 0xFF) continue;
        commands.emplace_back(static_cast<std::uint8_t>(2), static_cast<std::uint8_t>(value));
        if (commands.size() == 2) break;
    }
    return commands;
}

bool SelectTrack(ChipestraHandle handle, bool playing, std::pair<std::uint8_t, std::uint8_t> command) {
    if (playing) chipestra_stop_playback(handle);
    chipestra_send_command(handle, command.first, command.second, 0);
    const bool started = chipestra_start_playback(handle) == CHIPESTRA_OK;
    return started && FramesKeepGrowing(handle, 150, 8000);
}

std::vector<std::string> SplitBar(const std::string& value) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const std::size_t bar = value.find('|', start);
        parts.push_back(value.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return parts;
}

// The value of attribute `name` inside `text` (empty when absent); `begin`/`end` get the value's span.
std::string AttributeValue(const std::string& text, const std::string& name, std::size_t& begin, std::size_t& end) {
    const std::string key = " " + name + "=\"";
    const std::size_t at = text.find(key);
    if (at == std::string::npos) return {};
    begin = at + key.size();
    end = text.find('"', begin);
    return end == std::string::npos ? std::string() : text.substr(begin, end - begin);
}

// The number of consoles a game lists in <driver region="...|...">.
int RegionCount(const std::string& driverText) {
    std::size_t begin = 0, end = 0;
    const std::string value = AttributeValue(driverText, "region", begin, end);
    return value.empty() ? 1 : static_cast<int>(SplitBar(value).size());
}

// The text of the game's <driver> element ("" when it has none). A game that lists several consoles gets the
// values of the console `regionIndex` alone, as the application does when it makes one game of each (-1: as written).
std::string DriverElementText(const std::string& xml, int regionIndex) {
    const std::size_t begin = xml.find("<driver");
    if (begin == std::string::npos) return {};
    const std::size_t tagEnd = xml.find('>', begin);
    if (tagEnd == std::string::npos) return {};
    std::string text;
    if (xml[tagEnd - 1] == '/') {
        text = xml.substr(begin, tagEnd + 1 - begin);
    } else {
        const std::size_t close = xml.find("</driver>", tagEnd);
        if (close == std::string::npos) return {};
        text = xml.substr(begin, close + 9 - begin);
    }
    const int regions = RegionCount(text);
    if (regions > 1 && regionIndex >= 0) {
        for (const char* name : {"region", "warmup_frames", "release_cycle"}) {
            std::size_t b = 0, e = 0;
            const std::string value = AttributeValue(text, name, b, e);
            if (value.empty()) continue;
            const std::vector<std::string> parts = SplitBar(value);
            const std::string chosen = parts.size() == 1 ? parts[0] : parts[static_cast<std::size_t>(regionIndex) % parts.size()];
            text.replace(b, e - b, chosen);
        }
    }
    return text;
}

// Returns 1 when the game was exercised and passed, 0 when it was skipped, -1 when it failed.
int RunOne(const Pick& pick, const char* romRoot) {
    const auto text = ReadText(pick.Xml);
    if (!text) return 0;
    ChipestraGameDefinitionHandle gameHandle = nullptr;
    char detail[256] = {0};
    if (chipestra_parse_game_definition(text->c_str(), static_cast<std::uint32_t>(text->size()), &gameHandle, detail, sizeof(detail)) != CHIPESTRA_OK) return 0;
    ChipestraGameInfo gameInfo{};
    chipestra_game_definition_get_info(gameHandle, &gameInfo);
    std::vector<ChipestraRequiredResourceInfo> resources(gameInfo.resource_count);
    for (std::uint32_t i = 0; i < gameInfo.resource_count; ++i) {
        chipestra_game_definition_get_resource(gameHandle, i, &resources[i]);
        std::snprintf(resources[i].archive, sizeof(resources[i].archive), "%s", gameInfo.archive);
    }
    ChipestraResourceResolutionHandle resolutionHandle = nullptr;
    chipestra_resolve_resources(romRoot, resources.empty() ? nullptr : resources.data(), static_cast<std::uint32_t>(resources.size()), &resolutionHandle);
    ChipestraResolutionSummary summary{};
    if (resolutionHandle == nullptr || chipestra_resource_resolution_get_summary(resolutionHandle, &summary) != CHIPESTRA_OK || summary.ok == 0) {
        if (resolutionHandle != nullptr) chipestra_free_resource_resolution(resolutionHandle);
        chipestra_free_game_definition(gameHandle);
        std::printf("  (skipped %s: ROMs not resolved)\n", pick.Xml.filename().string().c_str()); return 0;
    }
    std::vector<ChipestraResolvedResource> resolved(summary.resolved_count);
    for (std::uint32_t i = 0; i < summary.resolved_count; ++i) chipestra_resource_resolution_get_resolved(resolutionHandle, i, &resolved[i]);
    // a game with a <driver> element hands its text to the machine as one more resource (as the application does)
    const std::string driverXml = DriverElementText(*text, pick.RegionIndex);
    if (!driverXml.empty()) {
        ChipestraResolvedResource driver{};
        std::snprintf(driver.logical_name, sizeof(driver.logical_name), "%s", "driver_xml");
        driver.data = reinterpret_cast<const std::uint8_t*>(driverXml.data());
        driver.size = driverXml.size();
        resolved.push_back(driver);
    }
    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    const bool loaded = chipestra_load_machine(handle, gameInfo.machine_id, gameInfo.variant_id, resolved.data(), static_cast<std::uint32_t>(resolved.size())) == CHIPESTRA_OK;
    chipestra_free_resource_resolution(resolutionHandle);
    chipestra_free_game_definition(gameHandle);
    if (!loaded) {
        chipestra_destroy_instance(handle);
        std::printf("  (skipped %s: load failed)\n", pick.Xml.filename().string().c_str()); return 0;
    }
    chipestra_select_null_output(handle);
    chipestra_start_audio_output(handle);

    const auto& c = pick.Commands;
    const auto second = c.size() > 1 ? c[1] : c[0];
    bool ok = true;
    auto step = [&](const char* what, bool result) {
        if (!result) std::printf("    step failed: %s\n", what);
        ok = result && ok;
    };
    step("first track", SelectTrack(handle, false, c[0]));
    step("switch while playing", SelectTrack(handle, true, second));
    step("the same track again", SelectTrack(handle, true, second));
    chipestra_stop_playback(handle);
    step("Stop, then select", SelectTrack(handle, false, c[0]));
    chipestra_stop_playback(handle);
    // chipestra_reset_machine needs the loaded-machine state, so the output is stopped around it
    chipestra_stop_audio_output(handle);
    const bool reset = chipestra_reset_machine(handle) == CHIPESTRA_OK;
    chipestra_select_null_output(handle);
    chipestra_start_audio_output(handle);
    step("machine reset", reset);
    step("reset, then select", SelectTrack(handle, false, c[0]));
    chipestra_stop_playback(handle);
    chipestra_stop_audio_output(handle);
    chipestra_unload_machine(handle);
    chipestra_destroy_instance(handle);
    std::printf("  %s (%s/%s): %s\n", pick.Xml.filename().string().c_str(), gameInfo.machine_id, gameInfo.variant_id, ok ? "ok" : "FAILED");
    return ok ? 1 : -1;
}

#if defined(_WIN32)
std::size_t ThreadCountOfThisProcess() {
    std::size_t count = 0;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    const DWORD pid = GetCurrentProcessId();
    for (BOOL ok = Thread32First(snapshot, &entry); ok; ok = Thread32Next(snapshot, &entry)) {
        if (entry.th32OwnerProcessID == pid) ++count;
    }
    CloseHandle(snapshot);
    return count;
}

std::size_t WorkingSetBytes() {
    PROCESS_MEMORY_COUNTERS counters{};
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) ? counters.WorkingSetSize : 0;
}
#endif

// Loads the game of `xml` into a new instance (as RunOne does) and returns it with the first selectable command.
ChipestraHandle LoadInstance(const std::filesystem::path& xml, const char* romRoot, std::pair<std::uint8_t, std::uint8_t>* firstCommand,
                             std::pair<std::uint8_t, std::uint8_t>* secondCommand = nullptr) {
    const auto text = ReadText(xml);
    if (!text) return nullptr;
    const XmlParseResult parsed = ParseGameDefinition(*text);
    if (parsed.Status != XmlParseStatus::Ok) return nullptr;
    const auto commands = SelectableCommands(parsed.Definition);
    if (commands.empty()) return nullptr;
    *firstCommand = commands[0];
    if (secondCommand != nullptr) *secondCommand = commands.size() > 1 ? commands[1] : commands[0];
    ChipestraGameDefinitionHandle gameHandle = nullptr;
    char detail[256] = {0};
    if (chipestra_parse_game_definition(text->c_str(), static_cast<std::uint32_t>(text->size()), &gameHandle, detail, sizeof(detail)) != CHIPESTRA_OK) return nullptr;
    ChipestraGameInfo gameInfo{};
    chipestra_game_definition_get_info(gameHandle, &gameInfo);
    std::vector<ChipestraRequiredResourceInfo> resources(gameInfo.resource_count);
    for (std::uint32_t i = 0; i < gameInfo.resource_count; ++i) {
        chipestra_game_definition_get_resource(gameHandle, i, &resources[i]);
        std::snprintf(resources[i].archive, sizeof(resources[i].archive), "%s", gameInfo.archive);
    }
    ChipestraResourceResolutionHandle resolutionHandle = nullptr;
    chipestra_resolve_resources(romRoot, resources.empty() ? nullptr : resources.data(), static_cast<std::uint32_t>(resources.size()), &resolutionHandle);
    ChipestraResolutionSummary summary{};
    if (resolutionHandle == nullptr || chipestra_resource_resolution_get_summary(resolutionHandle, &summary) != CHIPESTRA_OK || summary.ok == 0) {
        if (resolutionHandle != nullptr) chipestra_free_resource_resolution(resolutionHandle);
        chipestra_free_game_definition(gameHandle);
        return nullptr;
    }
    std::vector<ChipestraResolvedResource> resolved(summary.resolved_count);
    for (std::uint32_t i = 0; i < summary.resolved_count; ++i) chipestra_resource_resolution_get_resolved(resolutionHandle, i, &resolved[i]);
    const std::string driverXml = DriverElementText(*text, 0);
    if (!driverXml.empty()) {
        ChipestraResolvedResource driver{};
        std::snprintf(driver.logical_name, sizeof(driver.logical_name), "%s", "driver_xml");
        driver.data = reinterpret_cast<const std::uint8_t*>(driverXml.data());
        driver.size = driverXml.size();
        resolved.push_back(driver);
    }
    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    const bool loaded = chipestra_load_machine(handle, gameInfo.machine_id, gameInfo.variant_id, resolved.data(), static_cast<std::uint32_t>(resolved.size())) == CHIPESTRA_OK;
    chipestra_free_resource_resolution(resolutionHandle);
    chipestra_free_game_definition(gameHandle);
    if (!loaded) {
        chipestra_destroy_instance(handle);
        return nullptr;
    }
    return handle;
}

}  // namespace

void EveryMachineKeepsPlayingThroughTheCAbiAfterSwitchesAndReset() {
    std::printf("EveryMachineKeepsPlayingThroughTheCAbiAfterSwitchesAndReset\n");
    const char* romRoot = RomRoot();
    if (romRoot == nullptr || romRoot[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto anchor = FindDefinitionXml("sf.xml");
    if (!anchor) {
        std::printf("  SKIP: the xml folder was not found\n");
        return;
    }
    std::filesystem::path xmlRoot = anchor->parent_path();
    while (xmlRoot.has_parent_path() && xmlRoot.filename() != "xml" && xmlRoot.parent_path() != xmlRoot) xmlRoot = xmlRoot.parent_path();

    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(xmlRoot, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_regular_file(ec) && it->path().extension() == ".xml") files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());

    // the first game (in path order) of every machine/variant that has ROMs and selectable tracks
    std::map<std::string, bool> done;
    int exercised = 0;
    bool allOk = true;
    for (const std::filesystem::path& file : files) {
        const auto text = ReadText(file);
        if (!text) continue;
        const XmlParseResult parsed = ParseGameDefinition(*text);
        if (parsed.Status != XmlParseStatus::Ok) continue;
        const std::string key = parsed.Definition.Machine + "/" + parsed.Definition.Variant;
        if (done.count(key) != 0) continue;
        Pick pick;
        pick.Xml = file;
        pick.Commands = SelectableCommands(parsed.Definition);
        if (pick.Commands.empty()) continue;
        const int regions = RegionCount(DriverElementText(*text, -1));
        for (int region = 0; region < regions; ++region) {
            pick.RegionIndex = region;
            const int result = RunOne(pick, romRoot);
            if (result == 0) break;  // no ROMs here: the next game of the same machine may have them
            done[key] = true;
            ++exercised;
            if (result < 0) allOk = false;
        }
    }
    std::printf("  %d machine variants exercised\n", exercised);
    Check(allOk, "every machine keeps submitting audio after switches, a re-selection, a Stop and a machine reset");
}

void ManyGameSwitchesOverTheEndpointKeepTheOverflowAndTheResourcesFlat() {
    std::printf("ManyGameSwitchesOverTheEndpointKeepTheOverflowAndTheResourcesFlat\n");
#if !defined(_WIN32)
    std::printf("  SKIP: needs the Windows audio endpoint\n");
    return;
#else
    const char* romRoot = RomRoot();
    if (romRoot == nullptr || romRoot[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    const auto first = FindDefinitionXml("puckman.xml");
    const auto second = FindDefinitionXml("sf.xml");
    if (!first || !second) {
        std::printf("  SKIP: the xml folder was not found\n");
        return;
    }
    const std::filesystem::path games[2] = {*first, *second};
    std::uint64_t worstOverflow = 0;
    std::uint64_t totalUnderruns = 0;
    std::size_t baseThreads = 0, lastThreads = 0, baseMemory = 0, lastMemory = 0;
    int cycles = 0;
    const int kCycles = 10;
    const std::uint32_t kRates[5] = {0, 44100, 96000, 192000, 48000};
    for (int i = 0; i < kCycles; ++i) {
        std::pair<std::uint8_t, std::uint8_t> command{};
        ChipestraHandle handle = LoadInstance(games[i % 2], romRoot, &command);
        if (handle == nullptr) { std::printf("  SKIP: the ROMs of the two games are not here\n"); return; }
        if (chipestra_select_wasapi_shared_output(handle, kRates[i % 5]) != CHIPESTRA_OK) {
            chipestra_destroy_instance(handle);
            std::printf("  SKIP: no usable WASAPI render device\n");
            return;
        }
        chipestra_start_audio_output(handle);
        chipestra_send_command(handle, command.first, command.second, 0);
        chipestra_start_playback(handle);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        for (int again = 0; again < 6; ++again) {   // selecting tracks in quick succession
            chipestra_stop_playback(handle);
            chipestra_send_command(handle, command.first, command.second, 0);
            chipestra_start_playback(handle);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        ChipestraAudioOutputDiagnostics d{};
        chipestra_get_audio_output_diagnostics(handle, &d);
        worstOverflow = std::max<std::uint64_t>(worstOverflow, d.queue_overflow_count);
        totalUnderruns += d.underrun_count;
        std::printf("  switch %2d (rate %u): overflow %llu underruns %llu\n", i, kRates[i % 5], static_cast<unsigned long long>(d.queue_overflow_count), static_cast<unsigned long long>(d.underrun_count));
        chipestra_stop_playback(handle);
        chipestra_stop_audio_output(handle);
        chipestra_unload_machine(handle);
        chipestra_destroy_instance(handle);
        ++cycles;
        if (i == 1) { baseThreads = ThreadCountOfThisProcess(); baseMemory = WorkingSetBytes(); }
        lastThreads = ThreadCountOfThisProcess();
        lastMemory = WorkingSetBytes();
    }
    std::printf("  threads %zu -> %zu, working set %zu -> %zu MB\n", baseThreads, lastThreads, baseMemory >> 20, lastMemory >> 20);
    Check(cycles == kCycles, "the game was switched ten times over the audio endpoint");
    Check(worstOverflow == 0, "no switch overflows the endpoint queue");
    // The count is that of the whole process, in which Windows adds and removes worker threads of its own. A thread
    // left behind by every switch would add eight.
    Check(lastThreads < baseThreads + 4, "the thread count does not grow with the switches");
    Check(lastMemory < baseMemory + (48u << 20), "the working set does not keep growing with the switches");
#endif
}

namespace {

// An output that keeps every frame the playback pump submits.
class CaptureOutput final : public IAudioOutput {
public:
    void Initialize() override {}
    void Start() override {}
    void Stop() override {}
    void Flush() override {
        std::lock_guard<std::mutex> lock(mutex_);
        flushes_++;
    }
    void SubmitStereo(const StereoFrame* frames, std::size_t frameCount) override {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            frames_.insert(frames_.end(), frames, frames + frameCount);
        }
        changed_.notify_all();
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait(lock, [&] { return holdAt_ == 0 || frames_.size() < holdAt_; });
    }
    std::uint64_t SubmittedFrameCount() const override { return Size(); }
    ChipestraAudioOutputDiagnostics GetDiagnostics() const override { return {}; }
    void Shutdown() override {}

    // Keeps the pump inside SubmitStereo from the block that reaches `frames` on, until Release(). A pause or a stop
    // requested while it is held therefore ends after exactly that block, however loaded the machine is.
    void HoldAt(std::size_t frames) {
        std::lock_guard<std::mutex> lock(mutex_);
        holdAt_ = frames;
    }
    void Release() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            holdAt_ = 0;
        }
        changed_.notify_all();
    }
    std::size_t Size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return frames_.size();
    }
    // Blocks until `count` frames have been submitted (or the timeout passes); returns whether they have.
    bool WaitForSize(std::size_t count, int timeoutMs) {
        std::unique_lock<std::mutex> lock(mutex_);
        return changed_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] { return frames_.size() >= count; });
    }
    std::vector<StereoFrame> From(std::size_t begin, std::size_t count) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (begin >= frames_.size()) return {};
        const std::size_t end = std::min(frames_.size(), begin + count);
        return std::vector<StereoFrame>(frames_.begin() + static_cast<std::ptrdiff_t>(begin), frames_.begin() + static_cast<std::ptrdiff_t>(end));
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<StereoFrame> frames_;
    std::size_t holdAt_ = 0;
    int flushes_ = 0;
};

// Runs `request` (a pause or a stop, which waits for the block in progress) while `capture` holds the pump, and lets
// the pump go once the request has had time to be registered.
template <typename Request>
ChipestraResult RequestWhileHeld(CaptureOutput* capture, Request request) {
    std::thread release([capture] {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        capture->Release();
    });
    const ChipestraResult result = request();
    release.join();
    return result;
}

struct SongCommand {
    std::uint8_t Value = 0;
    std::uint8_t Auxiliary = 0;
};

// The first two songs a player would select (not controls, effects or WSG entries) with the auxiliary byte the player sends.
bool FirstTwoSongs(const std::filesystem::path& xml, SongCommand* a, SongCommand* b) {
    const auto text = ReadText(xml);
    if (!text) return false;
    const XmlParseResult parsed = ParseGameDefinition(*text);
    if (parsed.Status != XmlParseStatus::Ok) return false;
    std::vector<SongCommand> songs;
    for (const TrackDefinition& track : parsed.Definition.Tracks) {
        if (track.IsControlCommand || track.IsWsg || track.IsEffect) continue;
        const unsigned long value = std::strtoul(track.Command.c_str(), nullptr, 0);
        if (value > 0xFF) continue;
        songs.push_back({static_cast<std::uint8_t>(value), track.Auxiliary});
        if (songs.size() == 2) break;
    }
    if (songs.empty()) return false;
    *a = songs[0];
    *b = songs.size() > 1 ? songs[1] : songs[0];
    return true;
}

// Loads `xml`, gives the instance a capture output and the same analog-filter and level-matching settings every time.
ChipestraHandle LoadCapturing(const std::filesystem::path& xml, const char* romRoot, std::pair<std::uint8_t, std::uint8_t>* first,
                              std::pair<std::uint8_t, std::uint8_t>* second, CaptureOutput** capture) {
    ChipestraHandle handle = LoadInstance(xml, romRoot, first, second);
    if (handle == nullptr) return nullptr;
    auto output = std::make_unique<CaptureOutput>();
    *capture = output.get();
    if (ChipestraTestSelectOutput(handle, std::move(output)) != CHIPESTRA_OK) {
        chipestra_destroy_instance(handle);
        return nullptr;
    }
    chipestra_start_audio_output(handle);
    chipestra_set_analog_filter_mode(handle, CHIPESTRA_ANALOG_FILTER_MODEL2);
    chipestra_set_level_matching(handle, 1, 3.0f);
    return handle;
}

void Unload(ChipestraHandle handle) {
    chipestra_stop_playback(handle);
    chipestra_stop_audio_output(handle);
    chipestra_unload_machine(handle);
    chipestra_destroy_instance(handle);
}

struct Difference {
    std::size_t Frames = 0;      // frames compared
    std::size_t Mismatched = 0;  // frames where either channel differs
    std::size_t First = 0;       // index of the first mismatch
    double MaxAbs = 0.0;
};

Difference Compare(const std::vector<StereoFrame>& a, const std::vector<StereoFrame>& b) {
    Difference d;
    d.Frames = std::min(a.size(), b.size());
    bool seen = false;
    for (std::size_t i = 0; i < d.Frames; ++i) {
        const double dl = std::fabs(static_cast<double>(a[i].left) - b[i].left);
        const double dr = std::fabs(static_cast<double>(a[i].right) - b[i].right);
        if (dl != 0.0 || dr != 0.0) {
            ++d.Mismatched;
            if (!seen) { d.First = i; seen = true; }
            d.MaxAbs = std::max(d.MaxAbs, std::max(dl, dr));
        }
    }
    return d;
}

}  // namespace

void SelectingATrackWhilePausedStartsTheNewSongFromAFreshPipeline() {
    std::printf("SelectingATrackWhilePausedStartsTheNewSongFromAFreshPipeline\n");
    const char* romRoot = RomRoot();
    if (romRoot == nullptr || romRoot[0] == '\0') {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT is not set\n");
        return;
    }
    // One game of each kind of machine: Namco WSG, Model 2 SCSP, Model 3 SCSP, NES, FDS, X-Board.
    const char* kGames[] = {"puckman.xml", "vf2.xml", "vf3.xml", "smb3.xml", "metroid.xml", "afterburn2.xml"};
    const std::size_t kHead = 38400;      // 200 ms at 192 kHz
    const std::size_t kBefore = 96000;    // the first song plays this long before the switch
    int exercised = 0;
    for (const char* name : kGames) {
        const auto xml = FindDefinitionXml(name);
        if (!xml) { std::printf("  SKIP %s: xml not found\n", name); continue; }
        std::pair<std::uint8_t, std::uint8_t> unusedA{}, unusedB{};
        SongCommand a, b;
        CaptureOutput* capture = nullptr;
        if (!FirstTwoSongs(*xml, &a, &b)) { std::printf("  SKIP %s: no songs\n", name); continue; }

        // Fresh instance: B from the start.
        ChipestraHandle fresh = LoadCapturing(*xml, romRoot, &unusedA, &unusedB, &capture);
        if (fresh == nullptr) { std::printf("  SKIP %s: ROMs not here\n", name); continue; }
        chipestra_send_command(fresh, 2, b.Value, b.Auxiliary);
        chipestra_start_playback(fresh);
        const bool freshOk = capture->WaitForSize(kHead, 20000);
        const std::vector<StereoFrame> freshHead = capture->From(0, kHead);
        Unload(fresh);

        // A normal switch: A plays, Stop, B.
        ChipestraHandle normal = LoadCapturing(*xml, romRoot, &unusedA, &unusedB, &capture);
        // Both switches happen after the same number of frames of song A: a machine that keeps part of its state
        // across a selection would otherwise make the two runs differ.
        chipestra_send_command(normal, 2, a.Value, a.Auxiliary);
        capture->HoldAt(kBefore);
        chipestra_start_playback(normal);
        bool normalOk = capture->WaitForSize(kBefore, 20000);
        RequestWhileHeld(capture, [&] { return chipestra_stop_playback(normal); });
        chipestra_send_command(normal, 2, b.Value, b.Auxiliary);
        std::size_t mark = capture->Size();
        chipestra_start_playback(normal);
        normalOk = capture->WaitForSize(mark + kHead, 20000) && normalOk;
        const std::vector<StereoFrame> normalHead = capture->From(mark, kHead);
        Unload(normal);

        // The switch while paused: A plays, Pause, B, Resume.
        ChipestraHandle paused = LoadCapturing(*xml, romRoot, &unusedA, &unusedB, &capture);
        chipestra_send_command(paused, 2, a.Value, a.Auxiliary);
        capture->HoldAt(kBefore);
        chipestra_start_playback(paused);
        bool pausedOk = capture->WaitForSize(kBefore, 20000);
        const bool paused1 = pausedOk;
        const ChipestraResult pauseResult = RequestWhileHeld(capture, [&] { return chipestra_pause_playback(paused); });
        pausedOk = pauseResult == CHIPESTRA_OK && pausedOk;
        const ChipestraResult sendResult = chipestra_send_command(paused, 2, b.Value, b.Auxiliary);
        pausedOk = sendResult == CHIPESTRA_OK && pausedOk;
        mark = capture->Size();
        const ChipestraResult resumeResult = chipestra_resume_playback(paused);
        pausedOk = resumeResult == CHIPESTRA_OK && pausedOk;
        const bool resumed = capture->WaitForSize(mark + kHead, 20000);
        pausedOk = resumed && pausedOk;
        if (!pausedOk) {
            std::printf("  %s: paused run: first wait %d, pause %d, send %d, resume %d, after resume %d\n", name, paused1, pauseResult, sendResult, resumeResult, resumed);
        }
        const std::vector<StereoFrame> pausedHead = capture->From(mark, kHead);
        Unload(paused);

        double rms = 0.0;
        for (const StereoFrame& f : pausedHead) rms += static_cast<double>(f.left) * f.left + static_cast<double>(f.right) * f.right;
        rms = pausedHead.empty() ? 0.0 : std::sqrt(rms / (2.0 * static_cast<double>(pausedHead.size())));
        std::printf("  %s: fresh %d normal %d paused %d, RMS of the new song's first 200 ms %.5f\n", name, freshOk, normalOk, pausedOk, rms);
        Check(freshOk && normalOk && pausedOk, (std::string(name) + ": the three runs rendered 200 ms of the new song").c_str());
        const Difference vsNormal = Compare(pausedHead, normalHead);
        const Difference vsFresh = Compare(pausedHead, freshHead);
        const Difference normalVsFresh = Compare(normalHead, freshHead);
        std::printf("  %s: paused vs normal switch: %zu of %zu frames differ (first %zu, max %.6f); paused vs fresh: %zu (first %zu, max %.6f); normal vs fresh: %zu\n",
                    name, vsNormal.Mismatched, vsNormal.Frames, vsNormal.First, vsNormal.MaxAbs, vsFresh.Mismatched, vsFresh.First,
                    vsFresh.MaxAbs, normalVsFresh.Mismatched);
        Check(vsNormal.Frames == kHead && vsNormal.Mismatched == 0,
              (std::string(name) + ": a song selected while paused sounds exactly like the same selection from Stop").c_str());
        // Where a normal switch itself differs from a fresh start, the machine keeps part of its own state across a
        // selection (not the audio pipeline's doing), so only a game whose normal switch equals a fresh start is held to it.
        Check(vsFresh.Frames == kHead && (normalVsFresh.Mismatched != 0 || vsFresh.Mismatched == 0),
              (std::string(name) + ": a song selected while paused starts exactly like a fresh start (where the machine itself does)").c_str());
        ++exercised;
    }
    std::printf("  %d games exercised\n", exercised);
}
