// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Native-only lifecycle/determinism tests.
//
// Render() and the audio output pipeline have no full C ABI exposure without
// a real UI driving them, so most determinism checks call the chipestra_* ABI
// functions and internal types directly from native code. Built and run as part
// of the Native step of tools/verify.ps1.
//
// Plain assert-style checks are used deliberately. The deterministic checks do
// not wait on wall-clock time.

#include "chipestra_abi.h"

#include "address_space.h"
#include "bounded_frame_queue.h"
#include "clock.h"
#include "device_manager.h"
#include "machine_registry.h"
#include "memory_region.h"
#include "mixer.h"
#include "endpoint_resampler.h"
#include "endpoint_sample_format.h"
#include "null_audio_output.h"
#include "resource_resolver.h"
#include "scheduler.h"
#include "test_machine.h"
#include "wasapi_shared_output.h"

#include "afterburner2_reference_tests.h"
#include "ay8910_adapter_tests.h"
#include "game_definition_tests.h"
#include "gradius_machine_tests.h"
#include "gradius_reference_tests.h"
#include "k005289_adapter_tests.h"
#include "vlm5030_adapter_tests.h"
#include "resource_resolver_tests.h"
#include "rom_crc_search_tests.h"
#include "analog_filter_tests.h"
#include "sample_rate_converter_tests.h"
#include "segapcm_adapter_tests.h"
#include "spaceharrier_machine_tests.h"
#include "segapcm_board_tests.h"
#include "player_switch_tests.h"
#include "playback_fault_tests.h"
#include "outrun_machine_tests.h"
#include "outrun_reference_tests.h"
#include "test_support.h"
#include "xboard_machine_tests.h"
#include "ym2151_adapter_tests.h"
#include "ym2203_adapter_tests.h"
#include "msm5205_adapter_tests.h"
#include "darius_command_interface_tests.h"
#include "darius_machine_tests.h"
#include "darius_reference_tests.h"
#include "ym2610_adapter_tests.h"
#include "ninja_warriors_machine_tests.h"
#include "ninja_warriors_reference_tests.h"
#include "metalblack_machine_tests.h"
#include "metalblack_reference_tests.h"
#include "taito_ym2610_reference_tests.h"
#include "z80_ym2610_machine_tests.h"
#include "z80_adapter_tests.h"
#include "m68000_adapter_tests.h"
#include "model2_scsp_machine_tests.h"
#include "model3_machine_tests.h"
#include "i8039_adapter_tests.h"
#include "h6280_adapter_tests.h"
#include "m6809_adapter_tests.h"
#include "rp2a03_adapter_tests.h"
#include "sh2_adapter_tests.h"
#include "sh7604_onchip_tests.h"
#include "sega32x_pwm_tests.h"
#include "sega32x_system_tests.h"
#include "sega32x_pwm_machine_tests.h"
#include "nes_apu_adapter_tests.h"
#include "rp2c33_adapter_tests.h"
#include "vrc6_adapter_tests.h"
#include "namco_163_adapter_tests.h"
#include "nes_fme7_tests.h"
#include "nes_request_register_tests.h"
#include "sunsoft_5b_adapter_tests.h"
#include "md_sound_adapter_tests.h"
#include "megadrive_machine_tests.h"
#include "megadrive68k_machine_tests.h"
#include "vrc7_adapter_tests.h"
#include "fds_machine_tests.h"
#include "nes_machine_tests.h"
#include "nes_mmc3_tests.h"
#include "nes_vrc6_tests.h"
#include "nes_namco163_tests.h"
#include "nes_vrc7_tests.h"
#include "hd63701_adapter_tests.h"
#include "okim6295_adapter_tests.h"
#include "gyruss_machine_tests.h"
#include "bubble_system_bios_tests.h"
#include "gyruss_reference_tests.h"
#include "vapor_trail_machine_tests.h"
#include "vapor_trail_reference_tests.h"
#include "cus30_adapter_tests.h"
#include "dac8bitr2r_adapter_tests.h"
#include "dragon_spirit_machine_tests.h"
#include "namco_tceptor_machine_tests.h"
#include "cus60_machine_tests.h"
#include "system86_machine_tests.h"
#include "namco_galaga_machine_tests.h"
#include "namco_mappy_machine_tests.h"
#include "mame_route_tests.h"
#include "namco_nb1_machine_tests.h"
#include "namco_na1_machine_tests.h"
#include "namco_pacman_machine_tests.h"
#include "namco_polepos_machine_tests.h"
#include "namco_system2_machine_tests.h"
#include "sf_machine_tests.h"
#include "cps1_machine_tests.h"
#include "ay_boards_machine_tests.h"
#include "bionic_machine_tests.h"
#include "capcom_2203_machine_tests.h"
#include "megasys1_machine_tests.h"
#include "model1_machine_tests.h"
#include "level_matching_tests.h"
#include "routing_timeline_tests.h"
#include "sf_memory_map_tests.h"

#include <string>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

bool NearlyEqual(float a, float b) {
    float diff = a - b;
    if (diff < 0.0f) {
        diff = -diff;
    }
    return diff < 1e-6f;
}

// Waits (bounded) for `handle`'s selected output to report at least
// `minFrames` submitted. PlaybackPump renders asynchronously on its own thread,
// so no single call both renders and reports; bounded polling with short sleeps
// observes progress without making the deterministic checks time-dependent.
bool WaitForSubmittedFrames(ChipestraHandle handle, std::uint64_t minFrames, int timeoutMs) {
    constexpr int kPollIntervalMs = 5;
    for (int waited = 0; waited <= timeoutMs; waited += kPollIntervalMs) {
        ChipestraAudioOutputDiagnostics diagnostics{};
        if (chipestra_get_audio_output_diagnostics(handle, &diagnostics) == CHIPESTRA_OK &&
            diagnostics.submitted_frame_count >= minFrames) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(kPollIntervalMs));
    }
    return false;
}

// Part A: TestMachine's own determinism, independent of the C ABI/instance lifecycle.
void TestMachineDeterminism() {
    std::printf("TestMachineDeterminism\n");

    constexpr std::uint64_t kRenderCount = 10;

    TestMachine machine;
    machine.Initialize();
    Check(machine.LogicalChannels().size() == 1, "LogicalChannels().size() == 1");

    for (int iteration = 0; iteration < 3; ++iteration) {
        machine.Reset();
        Check(machine.RenderCallCount() == 0, "RenderCallCount() == 0 right after Reset()");
        for (std::uint64_t i = 0; i < kRenderCount; ++i) {
            machine.Render(EmuDuration(1), nullptr);
        }
        Check(machine.RenderCallCount() == kRenderCount,
              "RenderCallCount() == kRenderCount after kRenderCount Render() calls");
    }

    machine.Shutdown();
}

// The many-channel fixtures used by the Channel Meter UI tests: the channel list reaches the C ABI intact and
// out-of-range indexes are rejected.
void TestMachineManyChannelVariants() {
    std::printf("TestMachineManyChannelVariants\n");

    for (std::uint32_t count : {66u, 130u}) {
        const std::string variant = "CH" + std::to_string(count);
        ChipestraHandle handle = nullptr;
        Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "many-channel: create instance");
        Check(chipestra_load_machine(handle, "TEST_MACHINE", variant.c_str(), nullptr, 0) == CHIPESTRA_OK,
              "many-channel: load variant");
        std::uint32_t reported = 0;
        Check(chipestra_get_machine_channel_count(handle, &reported) == CHIPESTRA_OK && reported == count,
              "many-channel: channel count matches the variant");
        ChipestraLogicalChannelInfo info{};
        Check(chipestra_get_logical_channel_info(handle, count - 1, &info) == CHIPESTRA_OK,
              "many-channel: last channel readable");
        Check(chipestra_get_logical_channel_info(handle, count, &info) == CHIPESTRA_E_NOT_FOUND,
              "many-channel: index past the last channel is NOT_FOUND");
        Check(chipestra_unload_machine(handle) == CHIPESTRA_OK, "many-channel: unload");
        chipestra_destroy_instance(handle);
    }

    TestMachine machine(66);
    machine.Initialize();
    Check(machine.LogicalChannels().size() == 66, "TestMachine(66) has 66 channels");
    TestMachine zero(0);
    Check(zero.LogicalChannels().size() == 1, "TestMachine(0) falls back to 1 channel");
}

// Part B: the full Created -> MachineLoaded -> Created ABI cycle, repeated,
// must return identical result codes every time.
void AbiCycleDeterminism() {
    std::printf("AbiCycleDeterminism\n");

    for (int iteration = 0; iteration < 3; ++iteration) {
        ChipestraHandle handle = nullptr;
        Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "chipestra_create_instance() == CHIPESTRA_OK");
        Check(handle != nullptr, "handle != nullptr after create");

        Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK,
              "chipestra_load_machine(TEST_MACHINE) == CHIPESTRA_OK");
        Check(chipestra_reset_machine(handle) == CHIPESTRA_OK, "chipestra_reset_machine() == CHIPESTRA_OK");
        Check(chipestra_unload_machine(handle) == CHIPESTRA_OK, "chipestra_unload_machine() == CHIPESTRA_OK");

        chipestra_destroy_instance(handle);
    }
}

// Part C: invalid state transitions and an unknown machine_id are rejected
// with the documented error codes, not a crash.
void InvalidTransitionsAndUnknownMachine() {
    std::printf("InvalidTransitionsAndUnknownMachine\n");

    ChipestraHandle handle = nullptr;
    Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "setup: chipestra_create_instance() == CHIPESTRA_OK");

    // Created state: Reset/Unload are not valid yet.
    Check(chipestra_reset_machine(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_reset_machine() on Created == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_unload_machine(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_unload_machine() on Created == CHIPESTRA_E_INVALID_STATE");

    // Unknown machine_id.
    Check(chipestra_load_machine(handle, "NO_SUCH_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_load_machine(unknown id) == CHIPESTRA_E_NOT_FOUND");

    // Null-argument safety.
    Check(chipestra_load_machine(nullptr, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_load_machine(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_load_machine(handle, nullptr, "STANDARD", nullptr, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_load_machine(null machine_id) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_load_machine(handle, "TEST_MACHINE", nullptr, nullptr, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_load_machine(null variant_id) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_unload_machine(nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_unload_machine(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_reset_machine(nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_reset_machine(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");

    // Now actually load, then check the reverse invalid transition.
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK, "setup: chipestra_load_machine() == CHIPESTRA_OK");
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_load_machine() on MachineLoaded == CHIPESTRA_E_INVALID_STATE");

    // Ready (an output selected, nothing playing) accepts a reset; Playing does not.
    chipestra_select_null_output(handle);
    chipestra_start_audio_output(handle);
    chipestra_set_logical_channel_muted(handle, 0, 1);
    chipestra_set_logical_channel_gain(handle, 0, 0.5f);
    chipestra_set_logical_channel_pan(handle, 0, -0.5f);
    Check(chipestra_reset_machine(handle) == CHIPESTRA_OK, "chipestra_reset_machine() on Ready == CHIPESTRA_OK");
    ChipestraLogicalChannelInfo channel{};
    chipestra_get_logical_channel_info(handle, 0, &channel);
    Check(channel.muted == 1 && channel.gain == 0.5f && channel.pan == -0.5f, "chipestra_reset_machine() keeps mute, gain and pan");
    chipestra_start_playback(handle);
    Check(chipestra_reset_machine(handle) == CHIPESTRA_E_INVALID_STATE, "chipestra_reset_machine() on Playing == CHIPESTRA_E_INVALID_STATE");
    chipestra_stop_playback(handle);
    chipestra_stop_audio_output(handle);

    // MachineLoaded -> Dead is a valid transition (destroy without unload
    // first); the registry-based liveness check must then reject any further
    // use of the handle rather than touching freed memory.
    chipestra_destroy_instance(handle);
    Check(chipestra_reset_machine(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_reset_machine() on a destroyed handle == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_load_machine() on a destroyed handle == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_unload_machine(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_unload_machine() on a destroyed handle == CHIPESTRA_E_INVALID_STATE");
}

// Part D: ClockConverter round-trip, for several (globalTicksPerSecond,
// deviceRate) patterns, run repeatedly to confirm the conversion is both exact
// and deterministic.
void ClockConverterRoundTrip() {
    std::printf("ClockConverterRoundTrip\n");

    struct Pattern {
        std::uint64_t global_ticks_per_second;
        std::uint64_t device_hz;
    };
    const Pattern patterns[] = {
        {4'000'000, 1'000'000},   // 4 ticks per cycle
        {44'100 * 512, 44'100},   // 512 ticks per cycle
        {1'000'000, 4'000'000},   // 1 tick per 4 cycles
        {3'579'545, 3'579'545},   // 1:1
    };

    for (const Pattern& pattern : patterns) {
        ClockConverter converter(pattern.global_ticks_per_second, ClockRate(pattern.device_hz));

        // 4 and 1000 are both multiples of 4, which is the largest reduced
        // ticks-per-cycle denominator among the patterns above (pattern 3:
        // 1 tick per 4 cycles) - required for cycles -> ticks -> cycles to
        // round-trip exactly rather than lose precision to integer division
        // (documented on ClockConverter itself).
        for (std::uint64_t cycles : {std::uint64_t{0}, std::uint64_t{4}, std::uint64_t{1000}}) {
            for (int run = 0; run < 3; ++run) {
                EmuDuration ticks = converter.CyclesToTicks(cycles);
                std::uint64_t round_tripped = converter.TicksToCycles(ticks);
                Check(round_tripped == cycles, "CyclesToTicks/TicksToCycles round-trips exactly");
            }
        }
    }
}

// Part E: Scheduler orders events deterministically - by time, then by
// registration order among ties - across repeated runs.
void SchedulerDeterminism() {
    std::printf("SchedulerDeterminism\n");

    for (int run = 0; run < 3; ++run) {
        Scheduler scheduler;
        Scheduler::EventId a = scheduler.ScheduleAt(EmuTime(100));
        Scheduler::EventId b = scheduler.ScheduleAt(EmuTime(50));
        Scheduler::EventId c = scheduler.ScheduleAt(EmuTime(50));  // ties with b, registered after
        Scheduler::EventId d = scheduler.ScheduleAt(EmuTime(200));

        Check(scheduler.HasPendingEvent(), "HasPendingEvent() true after scheduling");
        Check(scheduler.NextEventTime() == EmuTime(50), "NextEventTime() == earliest (50)");

        Scheduler::EventId first = scheduler.PopNextEvent();
        Scheduler::EventId second = scheduler.PopNextEvent();
        Scheduler::EventId third = scheduler.PopNextEvent();
        Scheduler::EventId fourth = scheduler.PopNextEvent();

        Check(first == b, "pop order: b (t=50, registered first) before c");
        Check(second == c, "pop order: c (t=50, registered second)");
        Check(third == a, "pop order: a (t=100)");
        Check(fourth == d, "pop order: d (t=200) last");
        Check(!scheduler.HasPendingEvent(), "HasPendingEvent() false once drained");
    }

    // Cancel() removes a pending event without disturbing the rest.
    Scheduler scheduler;
    Scheduler::EventId keep = scheduler.ScheduleAt(EmuTime(10));
    Scheduler::EventId cancelled = scheduler.ScheduleAt(EmuTime(5));
    scheduler.Cancel(cancelled);
    Check(scheduler.NextEventTime() == EmuTime(10), "Cancel() removes the cancelled event");
    Check(scheduler.PopNextEvent() == keep, "surviving event still pops correctly after Cancel()");
}

// Part F: AddressSpace maps MemoryRegions, rejects overlapping registrations,
// and defers unmapped-access behavior to the caller-supplied handlers.
void AddressSpaceBehavior() {
    std::printf("AddressSpaceBehavior\n");

    MemoryRegion ram(0x1000, /*read_only=*/false);
    MemoryRegion rom(0x1000, /*read_only=*/true);

    int unmapped_read_calls = 0;
    int unmapped_write_calls = 0;
    AddressSpace space(
        [&unmapped_read_calls](std::uint64_t) {
            ++unmapped_read_calls;
            return std::uint8_t{0xFF};
        },
        [&unmapped_write_calls](std::uint64_t, std::uint8_t) { ++unmapped_write_calls; });

    space.Map(0x0000, 0x1000, &ram);
    space.Map(0x1000, 0x1000, &rom);

    bool overlap_rejected = false;
    try {
        space.Map(0x0800, 0x100, &ram);  // overlaps the RAM mapping above
    } catch (const std::logic_error&) {
        overlap_rejected = true;
    }
    Check(overlap_rejected, "Map() throws on an overlapping range");

    space.Write8(0x0010, 0x42);
    Check(space.Read8(0x0010) == 0x42, "mapped RAM read reflects a prior mapped write");

    bool rom_write_rejected = false;
    try {
        space.Write8(0x1000, 0x99);  // ROM region is read-only
    } catch (const std::logic_error&) {
        rom_write_rejected = true;
    }
    Check(rom_write_rejected, "writing a read-only-mapped region throws");

    Check(unmapped_read_calls == 0, "setup: no unmapped reads yet");
    (void)space.Read8(0x5000);  // well past both mappings
    Check(unmapped_read_calls == 1, "unmapped read dispatches to the caller-supplied handler");

    Check(unmapped_write_calls == 0, "setup: no unmapped writes yet");
    space.Write8(0x5000, 0x77);
    Check(unmapped_write_calls == 1, "unmapped write dispatches to the caller-supplied handler");
}

// Part G: DeviceManager exclusively owns Devices (no shared_ptr) and hands out
// non-owning references.
struct DummyDevice final : IDevice {};

void DeviceManagerOwnership() {
    std::printf("DeviceManagerOwnership\n");

    DeviceManager manager;
    Check(manager.Count() == 0, "DeviceManager starts empty");

    IDevice* first = manager.Add(std::make_unique<DummyDevice>());
    IDevice* second = manager.Add(std::make_unique<DummyDevice>());

    Check(manager.Count() == 2, "Count() == 2 after adding two devices");
    Check(first != nullptr && second != nullptr && first != second,
          "Add() returns distinct non-null non-owning references");
    // manager going out of scope destroys both owned devices; nothing else
    // holds ownership, so there is no double-free/leak to detect here beyond
    // this not crashing.
}

// Part H: linear pan law matches the documented formula at several pan values,
// including the two named extremes.
void MixerPanLaw() {
    std::printf("MixerPanLaw\n");

    const std::size_t kFrames = 4;
    const float kSampleValue = 1.0f;

    struct PanCase {
        float pan;
        float expected_left;
        float expected_right;
    };
    const PanCase cases[] = {
        {-1.0f, 1.0f, 0.0f},   // pan=-1 -> right ch=0
        {-0.5f, 0.75f, 0.25f},
        {0.0f, 0.5f, 0.5f},    // pan=0 -> left/right equal
        {0.5f, 0.25f, 0.75f},
        {1.0f, 0.0f, 1.0f},    // pan=+1 -> left ch=0
    };

    for (const PanCase& c : cases) {
        LogicalChannelSink sink;
        sink.RegisterChannel(0);
        std::vector<float> samples(kFrames, kSampleValue);
        sink.WriteSamples(0, samples.data(), samples.size());

        std::vector<LogicalChannel> channels(1);
        channels[0].Id = 0;
        channels[0].Pan = c.pan;

        Mixer mixer;
        std::vector<StereoFrame> out;
        mixer.MixBlock(sink, channels, kFrames, out);

        bool all_match = true;
        for (const StereoFrame& frame : out) {
            all_match = all_match && NearlyEqual(frame.left, c.expected_left) &&
                        NearlyEqual(frame.right, c.expected_right);
        }
        Check(all_match, "pan law matches expected L/R gains for this pan value");
    }
}

// Part I: a muted channel contributes nothing to the mix, and its Peak/RMS
// reflect that (zero).
void MixerMute() {
    std::printf("MixerMute\n");

    const std::size_t kFrames = 4;

    LogicalChannelSink sink;
    sink.RegisterChannel(0);
    std::vector<float> samples(kFrames, 1.0f);
    sink.WriteSamples(0, samples.data(), samples.size());

    std::vector<LogicalChannel> channels(1);
    channels[0].Id = 0;
    channels[0].Pan = 0.0f;
    channels[0].Mute = true;

    Mixer mixer;
    std::vector<StereoFrame> out;
    mixer.MixBlock(sink, channels, kFrames, out);

    bool all_silent = true;
    for (const StereoFrame& frame : out) {
        all_silent = all_silent && frame.left == 0.0f && frame.right == 0.0f;
    }
    Check(all_silent, "muted channel contributes zero to every output frame");
    Check(channels[0].Peak == 0.0f, "muted channel's Peak is zero");
    Check(channels[0].RMS == 0.0f, "muted channel's RMS is zero");
}

// Part J: two channels' contributions sum linearly.
void MixerLinearSummation() {
    std::printf("MixerLinearSummation\n");

    const std::size_t kFrames = 4;

    LogicalChannelSink sink;
    sink.RegisterChannel(0);
    sink.RegisterChannel(1);
    std::vector<float> samples_a(kFrames, 1.0f);
    std::vector<float> samples_b(kFrames, 0.5f);
    sink.WriteSamples(0, samples_a.data(), samples_a.size());
    sink.WriteSamples(1, samples_b.data(), samples_b.size());

    std::vector<LogicalChannel> channels(2);
    channels[0].Id = 0;
    channels[1].Id = 1;
    // Both channels default to Pan=0, Gain=1, Mute=false.

    Mixer mixer;
    std::vector<StereoFrame> out;
    mixer.MixBlock(sink, channels, kFrames, out);

    // pan=0 -> each channel contributes half its sample to each side:
    // 0.5*1.0 + 0.5*0.5 == 0.75.
    bool all_match = true;
    for (const StereoFrame& frame : out) {
        all_match = all_match && NearlyEqual(frame.left, 0.75f) && NearlyEqual(frame.right, 0.75f);
    }
    Check(all_match, "two channels' contributions sum linearly");
}

// Part K: TestMachine's Render() output flows through a real
// LogicalChannelSink into the Mixer end to end.
void TestMachineToMixerIntegration() {
    std::printf("TestMachineToMixerIntegration\n");

    const std::size_t kFrames = 8;

    TestMachine machine;
    machine.Initialize();
    LogicalChannelSink sink;
    machine.Render(EmuDuration(kFrames), &sink);

    Check(sink.HasChannel(TestMachine::kChannelId), "TestMachine registered its channel in the sink");
    Check(sink.ChannelBuffer(TestMachine::kChannelId).Size() == kFrames,
          "TestMachine wrote exactly kFrames samples");

    std::vector<LogicalChannel> channels(1);
    channels[0].Id = TestMachine::kChannelId;

    Mixer mixer;
    std::vector<StereoFrame> out;
    mixer.MixBlock(sink, channels, kFrames, out);

    // TestMachine's fixed pattern is {0.5, -0.5, 0.25, -0.25} repeating;
    // pan=0 halves it on each side.
    const float kExpectedPattern[4] = {0.25f, -0.25f, 0.125f, -0.125f};
    bool all_match = true;
    for (std::size_t i = 0; i < kFrames; ++i) {
        float expected = kExpectedPattern[i % 4];
        all_match = all_match && NearlyEqual(out[i].left, expected) && NearlyEqual(out[i].right, expected);
    }
    Check(all_match, "Mixer output matches TestMachine's fixed pattern (pan=0)");
}

// Part L: the full TestMachine -> Sink -> Mixer pipeline produces identical
// StereoFrame output across repeated runs, for the same fixed pan/mute/gain
// configuration and render duration.
void MixerPipelineDeterminism() {
    std::printf("MixerPipelineDeterminism\n");

    std::vector<StereoFrame> first_run_output;

    for (int run = 0; run < 3; ++run) {
        TestMachine machine;
        machine.Initialize();
        LogicalChannelSink sink;
        machine.Render(EmuDuration(Mixer::kBlockSizeFrames), &sink);

        std::vector<LogicalChannel> channels(1);
        channels[0].Id = TestMachine::kChannelId;
        channels[0].Pan = 0.3f;
        channels[0].Gain = 0.8f;

        Mixer mixer;
        std::vector<StereoFrame> out;
        mixer.MixBlock(sink, channels, Mixer::kBlockSizeFrames, out);

        if (run == 0) {
            first_run_output = out;
            Check(out.size() == Mixer::kBlockSizeFrames, "output has kBlockSizeFrames frames");
            continue;
        }

        bool matches = out.size() == first_run_output.size();
        for (std::size_t i = 0; matches && i < out.size(); ++i) {
            matches = out[i].left == first_run_output[i].left && out[i].right == first_run_output[i].right;
        }
        Check(matches, "run reproduces the first run's output exactly");
    }
}

// Which sample layouts the shared-mode output accepts, and how it writes them (no device needed).
void EndpointSampleFormatClassifiesAndConverts() {
    std::printf("EndpointSampleFormatClassifiesAndConverts\n");
    // tag: 1 = PCM, 3 = float, 0xFFFE = extensible.
    Check(ClassifyEndpointFormat(3, 32, false, false) == EndpointSampleKind::Float32, "float32 tag");
    Check(ClassifyEndpointFormat(0xFFFE, 32, true, false) == EndpointSampleKind::Float32, "extensible float32");
    Check(ClassifyEndpointFormat(1, 16, false, false) == EndpointSampleKind::Pcm16, "PCM16 tag");
    Check(ClassifyEndpointFormat(0xFFFE, 16, false, true) == EndpointSampleKind::Pcm16, "extensible PCM16 is accepted");
    Check(ClassifyEndpointFormat(0xFFFE, 24, false, true) == EndpointSampleKind::Pcm24, "extensible PCM24");
    Check(ClassifyEndpointFormat(1, 24, false, false) == EndpointSampleKind::Pcm24, "PCM24 tag");
    Check(ClassifyEndpointFormat(0xFFFE, 32, false, true) == EndpointSampleKind::Pcm32, "extensible PCM in a 32-bit container");
    Check(ClassifyEndpointFormat(3, 64, false, false) == EndpointSampleKind::Unsupported, "float64 is not supported");
    Check(ClassifyEndpointFormat(0xFFFE, 16, false, false) == EndpointSampleKind::Unsupported, "extensible with another sub-format");
    Check(ClassifyEndpointFormat(1, 8, false, false) == EndpointSampleKind::Unsupported, "8-bit PCM is not supported");

    std::vector<StereoFrame> frames(3);
    frames[0].left = 1.0f;   frames[0].right = -1.0f;
    frames[1].left = 0.5f;   frames[1].right = 0.0f;
    frames[2].left = 2.0f;   frames[2].right = -2.0f;  // over full scale: clamped by the integer layouts

    std::uint8_t buf[3 * 3 * 4] = {};  // 3 frames, 3 channels, up to 4 bytes
    WriteEndpointFrames(EndpointSampleKind::Pcm16, buf, frames, 3, 2);
    const auto* s16 = reinterpret_cast<const std::int16_t*>(buf);
    Check(s16[0] == 32767 && s16[1] == -32767 && s16[2] == 0, "PCM16: full scale, silent third channel");
    Check(s16[3] == 16383 && s16[4] == 0, "PCM16: half scale truncates toward zero as before");
    Check(s16[6] == 32767 && s16[7] == -32768, "PCM16: clamped");

    WriteEndpointFrames(EndpointSampleKind::Pcm24, buf, frames, 3, 3);
    auto s24 = [&](int i) {
        std::int32_t v = buf[i * 3] | (buf[i * 3 + 1] << 8) | (buf[i * 3 + 2] << 16);
        return (v & 0x800000) ? v - 0x1000000 : v;
    };
    Check(s24(0) == 8388607 && s24(1) == -8388607 && s24(2) == 0, "PCM24: full scale, silent third channel");
    Check(s24(3) == 4194303 && s24(4) == 0, "PCM24: half scale");
    Check(s24(6) == 8388607 && s24(7) == -8388608, "PCM24: clamped");

    WriteEndpointFrames(EndpointSampleKind::Pcm32, buf, frames, 3, 4);
    const auto* s32 = reinterpret_cast<const std::int32_t*>(buf);
    Check(s32[0] == 2147483647 && s32[1] == -2147483647 && s32[2] == 0, "PCM32: full scale, silent third channel");
    Check(s32[6] == 2147483647 && s32[7] == INT32_MIN, "PCM32: clamped");

    WriteEndpointFrames(EndpointSampleKind::Float32, buf, frames, 2, 4);
    const auto* f32 = reinterpret_cast<const float*>(buf);
    Check(f32[0] == 1.0f && f32[1] == -1.0f && f32[2] == 0.5f && f32[3] == 0.0f, "float32: written as is");

    std::memset(buf, 0xAB, sizeof(buf));
    WriteEndpointFrames(EndpointSampleKind::Unsupported, buf, frames, 2, 2);
    bool silent = true;
    for (int i = 0; i < 3 * 2 * 2; ++i) silent = silent && buf[i] == 0;
    Check(silent, "an unsupported layout writes silence");
}

// EndpointResampler - the canonical 192kHz -> endpoint-rate SRC used inside
// WasapiSharedOutput. Tested here (no real device needed) so the down-rate path
// is covered even on a dev box whose endpoint runs at 192kHz.
void EndpointResamplerBehavior() {
    std::printf("EndpointResamplerBehavior\n");

    const std::size_t block = Mixer::kBlockSizeFrames;  // 256
    std::vector<StereoFrame> canon(block);

    // 1. passthrough at the canonical rate: identity copy, same count.
    {
        EndpointResampler r(Mixer::kCanonicalSampleRateHz);
        Check(r.IsPassthrough(), "endpoint SRC: 192kHz endpoint is passthrough");
        for (std::size_t i = 0; i < block; ++i) canon[i] = StereoFrame{0.25f, -0.5f};
        const auto& out = r.ProcessBlock(canon.data(), block);
        Check(out.size() == block && out[0].left == 0.25f && out[0].right == -0.5f,
              "endpoint SRC: passthrough returns the block unchanged");
    }

    // 2. 48kHz: exactly 64 output frames per 256-frame block, and a 1kHz sine
    //    stays 1kHz (counted via zero crossings over ~1s of output).
    {
        EndpointResampler r(48000);
        Check(!r.IsPassthrough(), "endpoint SRC: 48kHz endpoint resamples");
        std::size_t totalOut = 0;
        std::uint64_t phase = 0;
        int crossings = 0;
        float prev = 0.0f;
        bool havePrev = false;
        for (int b = 0; b < 750; ++b) {  // ~1s of canonical audio
            for (std::size_t i = 0; i < block; ++i, ++phase) {
                const float s = std::sin(2.0f * 3.14159265f * 1000.0f * static_cast<float>(phase) /
                                         static_cast<float>(Mixer::kCanonicalSampleRateHz));
                canon[i] = StereoFrame{s, s};
            }
            const auto& out = r.ProcessBlock(canon.data(), block);
            if (b == 0) Check(out.size() == 64, "endpoint SRC: 256 canonical frames -> 64 at 48kHz");
            totalOut += out.size();
            for (const StereoFrame& f : out) {
                if (havePrev && ((prev < 0.0f) != (f.left < 0.0f))) ++crossings;
                prev = f.left;
                havePrev = true;
            }
        }
        Check(totalOut == 750 * 64, "endpoint SRC: 48kHz output frame count is exact over many blocks");
        // 1kHz -> ~2000 zero crossings/sec; allow slack for the window edges.
        Check(crossings >= 1960 && crossings <= 2040, "endpoint SRC: 48kHz output holds the 1kHz tone");
    }

    // 3. 44.1kHz: non-integer ratio - output count carries the remainder, so
    //    the long-run total tracks the rate to within a frame or two.
    {
        EndpointResampler r(44100);
        std::size_t totalOut = 0;
        for (int b = 0; b < 400; ++b) {
            for (std::size_t i = 0; i < block; ++i) canon[i] = StereoFrame{0.1f, 0.1f};
            totalOut += r.ProcessBlock(canon.data(), block).size();
        }
        const double expected = 400.0 * block * 44100.0 / Mixer::kCanonicalSampleRateHz;
        Check(std::fabs(static_cast<double>(totalOut) - expected) <= 2.0,
              "endpoint SRC: 44.1kHz total output frame count tracks the rate (fractional carry)");
    }

    // 4. determinism: same input sequence -> identical output.
    {
        auto run = [&](std::vector<StereoFrame>& acc) {
            EndpointResampler r(48000);
            for (int b = 0; b < 50; ++b) {
                for (std::size_t i = 0; i < block; ++i)
                    canon[i] = StereoFrame{static_cast<float>((b + i) % 7) * 0.1f - 0.3f, 0.2f};
                const auto& out = r.ProcessBlock(canon.data(), block);
                acc.insert(acc.end(), out.begin(), out.end());
            }
        };
        std::vector<StereoFrame> a, c;
        run(a);
        run(c);
        bool same = a.size() == c.size();
        for (std::size_t i = 0; same && i < a.size(); ++i)
            same = a[i].left == c[i].left && a[i].right == c[i].right;
        Check(same, "endpoint SRC: deterministic across runs");
    }
}

// Part M: NullAudioOutput opens no real device and does nothing but count
// submitted frames.
void NullAudioOutputBehavior() {
    std::printf("NullAudioOutputBehavior\n");

    NullAudioOutput output;
    output.Initialize();
    output.Start();

    Check(output.SubmittedFrameCount() == 0, "SubmittedFrameCount() == 0 before any submission");

    StereoFrame frames[4] = {};
    output.SubmitStereo(frames, 4);
    Check(output.SubmittedFrameCount() == 4, "SubmittedFrameCount() == 4 after submitting 4 frames");

    output.SubmitStereo(frames, 4);
    Check(output.SubmittedFrameCount() == 8, "SubmittedFrameCount() accumulates across calls");

    output.Stop();
    output.Shutdown();
}

// Part N: the full Created -> MachineLoaded -> Ready -> Playing -> Paused ->
// Playing -> Ready -> ... -> Dead cycle through the C ABI, plus the invalid
// transitions guarded along the way. PlaybackPump owns rendering once
// chipestra_start_playback is called, so progress is observed by polling
// diagnostics (WaitForSubmittedFrames) rather than a synchronous call.
void PlaybackStateMachine() {
    std::printf("PlaybackStateMachine\n");

    ChipestraHandle handle = nullptr;
    Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "setup: chipestra_create_instance() == CHIPESTRA_OK");
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK, "setup: chipestra_load_machine() == CHIPESTRA_OK");

    Check(chipestra_start_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_start_playback() before Ready == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_start_audio_output(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_start_audio_output() before an output is selected == CHIPESTRA_E_INVALID_STATE");

    Check(chipestra_select_null_output(handle) == CHIPESTRA_OK, "chipestra_select_null_output() == CHIPESTRA_OK");
    Check(chipestra_select_null_output(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_select_null_output() again with one already selected == CHIPESTRA_E_INVALID_STATE");

    Check(chipestra_start_audio_output(handle) == CHIPESTRA_OK,
          "chipestra_start_audio_output() == CHIPESTRA_OK (MachineLoaded -> Ready)");
    Check(chipestra_start_audio_output(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_start_audio_output() again while Ready == CHIPESTRA_E_INVALID_STATE");

    Check(chipestra_pause_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_pause_playback() before Playing == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_stop_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_stop_playback() before Playing == CHIPESTRA_E_INVALID_STATE");

    Check(chipestra_start_playback(handle) == CHIPESTRA_OK, "chipestra_start_playback() == CHIPESTRA_OK (Ready -> Playing)");
    Check(chipestra_start_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_start_playback() again while Playing == CHIPESTRA_E_INVALID_STATE");
    Check(WaitForSubmittedFrames(handle, Mixer::kBlockSizeFrames, 1000),
          "PlaybackPump renders and submits at least one block within the timeout");

    // chipestra_get_machine_channel_count is safe to call while Playing,
    // concurrently with the PlaybackPump thread actively rendering (see its
    // comment in chipestra_abi.h).
    uint32_t playingChannelCount = 0;
    Check(chipestra_get_machine_channel_count(handle, &playingChannelCount) == CHIPESTRA_OK && playingChannelCount == 1,
          "chipestra_get_machine_channel_count() while Playing == CHIPESTRA_OK, TestMachine has 1 channel");

    Check(chipestra_pause_playback(handle) == CHIPESTRA_OK, "chipestra_pause_playback() == CHIPESTRA_OK (Playing -> Paused)");
    Check(chipestra_pause_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_pause_playback() again while Paused == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_start_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_start_playback() while Paused == CHIPESTRA_E_INVALID_STATE");

    // chipestra_pause_playback() only signals the worker; a render already in
    // flight at that exact moment still completes (at most one block's
    // worth). Let that settle before taking the baseline, so the two
    // snapshots below are both unambiguously "after pause".
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    ChipestraAudioOutputDiagnostics paused_diagnostics{};
    chipestra_get_audio_output_diagnostics(handle, &paused_diagnostics);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    ChipestraAudioOutputDiagnostics still_paused_diagnostics{};
    chipestra_get_audio_output_diagnostics(handle, &still_paused_diagnostics);
    Check(still_paused_diagnostics.submitted_frame_count == paused_diagnostics.submitted_frame_count,
          "no new frames are submitted while Paused");

    Check(chipestra_resume_playback(handle) == CHIPESTRA_OK, "chipestra_resume_playback() == CHIPESTRA_OK (Paused -> Playing)");
    Check(chipestra_resume_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_resume_playback() again while Playing == CHIPESTRA_E_INVALID_STATE");
    Check(WaitForSubmittedFrames(handle, paused_diagnostics.submitted_frame_count + Mixer::kBlockSizeFrames, 1000),
          "playback resumes rendering after chipestra_resume_playback()");

    Check(chipestra_stop_playback(handle) == CHIPESTRA_OK, "chipestra_stop_playback() == CHIPESTRA_OK (Playing -> Ready)");
    Check(chipestra_stop_playback(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_stop_playback() again while Ready == CHIPESTRA_E_INVALID_STATE");

    ChipestraAudioOutputDiagnostics stopped_diagnostics{};
    chipestra_get_audio_output_diagnostics(handle, &stopped_diagnostics);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    ChipestraAudioOutputDiagnostics still_stopped_diagnostics{};
    chipestra_get_audio_output_diagnostics(handle, &still_stopped_diagnostics);
    Check(still_stopped_diagnostics.submitted_frame_count == stopped_diagnostics.submitted_frame_count,
          "no new frames are submitted after chipestra_stop_playback() - the worker thread actually stopped");

    Check(chipestra_stop_audio_output(handle) == CHIPESTRA_OK,
          "chipestra_stop_audio_output() == CHIPESTRA_OK (Ready -> MachineLoaded)");
    Check(chipestra_stop_audio_output(handle) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_stop_audio_output() again == CHIPESTRA_E_INVALID_STATE (already MachineLoaded)");

    Check(chipestra_unload_machine(handle) == CHIPESTRA_OK, "chipestra_unload_machine() == CHIPESTRA_OK after stopping output");

    chipestra_destroy_instance(handle);
}

// chipestra_send_command's state gating - valid outside of Playing (the
// PlaybackPump thread owns the Machine once playback starts), rejected during
// Playing, and argument-validated independent of state.
void SendCommandAbi() {
    std::printf("SendCommandAbi\n");

    Check(chipestra_send_command(nullptr, 2, 0, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "send_command(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");

    ChipestraHandle handle = nullptr;
    Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "setup: chipestra_create_instance() == CHIPESTRA_OK");

    Check(chipestra_send_command(handle, 2, 0x92, 0) == CHIPESTRA_E_INVALID_STATE,
          "send_command before a Machine is loaded (Created) == CHIPESTRA_E_INVALID_STATE");

    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK, "setup: chipestra_load_machine() == CHIPESTRA_OK");
    Check(chipestra_send_command(handle, 5, 0, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "send_command(kind=5, out of MusicCommandKind range) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_send_command(handle, 255, 0, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "send_command(kind=255) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_send_command(handle, 3, 0, 0) == CHIPESTRA_E_UNSUPPORTED_COMMAND,
          "send_command(kind=Wsg) to a Machine that has no WSG requests == CHIPESTRA_E_UNSUPPORTED_COMMAND");
    Check(chipestra_send_command(handle, 2, 0x92, 0) == CHIPESTRA_OK, "send_command(Raw) while MachineLoaded == CHIPESTRA_OK");
    Check(chipestra_send_command_wide(handle, 2, 0x92, 0) == CHIPESTRA_OK,
          "send_command_wide with a number up to 0xFF behaves as send_command");
    Check(chipestra_send_command_wide(handle, 2, 0x100, 0) == CHIPESTRA_E_UNSUPPORTED_COMMAND,
          "send_command_wide with a number above 0xFF to a Machine that does not take one == CHIPESTRA_E_UNSUPPORTED_COMMAND");

    Check(chipestra_select_null_output(handle) == CHIPESTRA_OK, "setup: chipestra_select_null_output() == CHIPESTRA_OK");
    Check(chipestra_start_audio_output(handle) == CHIPESTRA_OK, "setup: chipestra_start_audio_output() == CHIPESTRA_OK (-> Ready)");
    Check(chipestra_send_command(handle, 0, 1, 0) == CHIPESTRA_OK, "send_command(TrackSelect) while Ready == CHIPESTRA_OK");

    Check(chipestra_start_playback(handle) == CHIPESTRA_OK, "setup: chipestra_start_playback() == CHIPESTRA_OK (-> Playing)");
    Check(chipestra_send_command(handle, 2, 0x93, 0) == CHIPESTRA_E_INVALID_STATE,
          "send_command while Playing == CHIPESTRA_E_INVALID_STATE (pump thread owns the Machine)");

    Check(chipestra_pause_playback(handle) == CHIPESTRA_OK, "setup: chipestra_pause_playback() == CHIPESTRA_OK (-> Paused)");
    Check(chipestra_send_command(handle, 1, 0, 0) == CHIPESTRA_OK, "send_command(Stop) while Paused == CHIPESTRA_OK");

    chipestra_stop_playback(handle);
    chipestra_stop_audio_output(handle);
    chipestra_unload_machine(handle);
    chipestra_destroy_instance(handle);
}

// Part O: the Playback API's null-handle safety.
void PlaybackNullArgumentSafety() {
    std::printf("PlaybackNullArgumentSafety\n");

    Check(chipestra_start_playback(nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_start_playback(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_pause_playback(nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_pause_playback(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_resume_playback(nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_resume_playback(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_stop_playback(nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_stop_playback(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
}

// Part P: Stop/output-switch resets worker/queue/counters consistently, and
// repeated start/stop playback cycles neither crash nor leave the worker thread
// running.
void PlaybackStopStartCyclesAreClean() {
    std::printf("PlaybackStopStartCyclesAreClean\n");

    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0);
    chipestra_select_null_output(handle);
    chipestra_start_audio_output(handle);

    for (int cycle = 0; cycle < 3; ++cycle) {
        Check(chipestra_start_playback(handle) == CHIPESTRA_OK, "chipestra_start_playback() == CHIPESTRA_OK each cycle");
        Check(WaitForSubmittedFrames(handle, Mixer::kBlockSizeFrames, 1000),
              "playback renders at least one block each cycle");
        Check(chipestra_stop_playback(handle) == CHIPESTRA_OK, "chipestra_stop_playback() == CHIPESTRA_OK each cycle");
    }

    // Switching outputs: a freshly-selected output is a brand new
    // IAudioOutput instance, so its counters start at 0 - proving the
    // switch doesn't inherit stale state from the one it replaced.
    Check(chipestra_stop_audio_output(handle) == CHIPESTRA_OK, "chipestra_stop_audio_output() == CHIPESTRA_OK before switching");
    Check(chipestra_select_null_output(handle) == CHIPESTRA_OK, "chipestra_select_null_output() == CHIPESTRA_OK (fresh output)");
    Check(chipestra_start_audio_output(handle) == CHIPESTRA_OK, "chipestra_start_audio_output() == CHIPESTRA_OK (fresh output)");

    ChipestraAudioOutputDiagnostics fresh_diagnostics{};
    chipestra_get_audio_output_diagnostics(handle, &fresh_diagnostics);
    Check(fresh_diagnostics.submitted_frame_count == 0,
          "a freshly-selected output's SubmittedFrameCount starts at 0");

    chipestra_destroy_instance(handle);
}

// Part Q: BoundedFrameQueue push/pop bookkeeping and the "drop the tail, never
// block, count what was dropped" overflow policy. Fully deterministic - no real
// audio device involved.
void BoundedFrameQueueBehavior() {
    std::printf("BoundedFrameQueueBehavior\n");

    BoundedFrameQueue queue(4);
    Check(queue.Capacity() == 4, "Capacity() == 4");
    Check(queue.Size() == 0, "Size() == 0 initially");

    StereoFrame three[3] = {{1, 1}, {2, 2}, {3, 3}};
    std::size_t pushed = queue.Push(three, 3);
    Check(pushed == 3, "Push() of 3 into capacity-4 queue accepts all 3");
    Check(queue.Size() == 3, "Size() == 3 after pushing 3");

    // Only 1 slot free; pushing 2 more should accept 1 and report 1 short.
    StereoFrame two[2] = {{4, 4}, {5, 5}};
    pushed = queue.Push(two, 2);
    Check(pushed == 1, "Push() onto an almost-full queue accepts only what fits (drop, not block)");
    Check(queue.Size() == 4, "Size() == Capacity() once full");

    StereoFrame popped[4] = {};
    std::size_t popped_count = queue.Pop(popped, 4);
    Check(popped_count == 4, "Pop() drains everything that was actually enqueued");
    Check(popped[0].left == 1 && popped[1].left == 2 && popped[2].left == 3 && popped[3].left == 4,
          "Pop() preserves FIFO order, including across the wraparound this sequence causes");

    Check(queue.Size() == 0, "Size() == 0 after draining");
    queue.Push(three, 3);
    queue.Clear();
    Check(queue.Size() == 0, "Clear() empties the queue");
}

// Part R: WasapiSharedOutput against the real default render device. This stays
// integration-level: if this machine has no default render endpoint,
// Initialize() throwing is treated as "skip, don't fail the suite" - the point
// is that when a device IS available, the pipeline doesn't crash and the
// diagnostics move the way they should.
void WasapiSharedOutputBehavior() {
    std::printf("WasapiSharedOutputBehavior\n");

    WasapiSharedOutput output;
    try {
        output.Initialize();
    } catch (const std::exception& ex) {
        std::printf("  SKIP: WasapiSharedOutput::Initialize() threw (%s) - no usable render device on "
                    "this machine; skipping the WASAPI integration checks\n",
                    ex.what());
        return;
    }

    ChipestraAudioOutputDiagnostics initial = output.GetDiagnostics();
    Check(initial.buffer_frame_capacity > 0, "BufferFrameCapacity > 0 after Initialize()");
    Check(initial.submitted_frame_count == 0, "SubmittedFrameCount == 0 before Start()");

    output.Start();

    std::vector<StereoFrame> block(Mixer::kBlockSizeFrames, StereoFrame{0.0f, 0.0f});
    output.SubmitStereo(block.data(), block.size());

    Check(output.SubmittedFrameCount() == Mixer::kBlockSizeFrames,
          "SubmittedFrameCount() == kBlockSizeFrames after one SubmitStereo() call");

    ChipestraAudioOutputDiagnostics after_submit = output.GetDiagnostics();
    Check(after_submit.worker_wake_count >= 1, "WorkerWakeCount increases on SubmitStereo()");

    // Force an overflow: one call whose resampled (endpoint-rate) size exceeds
    // the queue capacity (buffer_frame_capacity * 4). SubmitStereo() resamples
    // canonical 192kHz -> endpoint rate internally, so scale the canonical count
    // up by the rate ratio, then double it for margin.
    const double rate_ratio =
        static_cast<double>(Mixer::kCanonicalSampleRateHz) / static_cast<double>(std::max(1u, output.EndpointSampleRateHz()));
    std::size_t oversized_count =
        static_cast<std::size_t>(static_cast<double>(initial.buffer_frame_capacity) * 4.0 * rate_ratio) * 2 + 1000;
    std::vector<StereoFrame> oversized(oversized_count, StereoFrame{0.0f, 0.0f});
    output.SubmitStereo(oversized.data(), oversized.size());
    ChipestraAudioOutputDiagnostics after_overflow = output.GetDiagnostics();
    Check(after_overflow.queue_overflow_count > 0,
          "QueueOverflowCount increases when a submission exceeds queue capacity");

    output.Stop();
    output.Shutdown();
    // Reaching here without an exception/crash across Initialize -> Start ->
    // SubmitStereo (normal and oversized) -> Stop -> Shutdown is itself the main
    // thing this test proves.
    Check(true, "Initialize/Start/Submit/Stop/Shutdown completed without crashing");
}

// Part S: the WASAPI output ABI functions, exercised the same way as the Null
// Output ones - tolerant of "no device".
void WasapiOutputAbi() {
    std::printf("WasapiOutputAbi\n");

    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0);

    ChipestraResult select_result = chipestra_select_wasapi_shared_output(handle, 0);
    if (select_result != CHIPESTRA_OK) {
        Check(select_result == CHIPESTRA_E_INTERNAL,
              "chipestra_select_wasapi_shared_output() fails cleanly (CHIPESTRA_E_INTERNAL) with no usable device");
        std::printf("  SKIP: no usable WASAPI render device; skipping the rest of WasapiOutputAbi\n");
        chipestra_destroy_instance(handle);
        return;
    }
    Check(true, "chipestra_select_wasapi_shared_output() == CHIPESTRA_OK");

    Check(chipestra_select_wasapi_shared_output(handle, 0) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_select_wasapi_shared_output() again with one already selected == CHIPESTRA_E_INVALID_STATE");

    Check(chipestra_start_audio_output(handle) == CHIPESTRA_OK, "chipestra_start_audio_output() == CHIPESTRA_OK (WASAPI)");

    ChipestraAudioOutputDiagnostics diagnostics{};
    Check(chipestra_get_audio_output_diagnostics(handle, &diagnostics) == CHIPESTRA_OK,
          "chipestra_get_audio_output_diagnostics() == CHIPESTRA_OK once Ready");
    Check(diagnostics.buffer_frame_capacity > 0, "diagnostics.buffer_frame_capacity > 0");

    Check(chipestra_start_playback(handle) == CHIPESTRA_OK, "chipestra_start_playback() over WASAPI == CHIPESTRA_OK");
    Check(WaitForSubmittedFrames(handle, Mixer::kBlockSizeFrames, 1000),
          "playback over WASAPI submits at least kBlockSizeFrames within the timeout");
    Check(chipestra_stop_playback(handle) == CHIPESTRA_OK, "chipestra_stop_playback() over WASAPI == CHIPESTRA_OK");

    Check(chipestra_stop_audio_output(handle) == CHIPESTRA_OK, "chipestra_stop_audio_output() == CHIPESTRA_OK (WASAPI)");
    Check(chipestra_get_audio_output_diagnostics(handle, &diagnostics) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_get_audio_output_diagnostics() after stop == CHIPESTRA_E_INVALID_STATE (no output selected)");

    chipestra_destroy_instance(handle);
}

void AudioOutputDiagnosticsNullArgumentSafety() {
    std::printf("AudioOutputDiagnosticsNullArgumentSafety\n");

    ChipestraAudioOutputDiagnostics diagnostics{};
    Check(chipestra_get_audio_output_diagnostics(nullptr, &diagnostics) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_audio_output_diagnostics(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_select_wasapi_shared_output(nullptr, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_select_wasapi_shared_output(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");

    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0);
    Check(chipestra_get_audio_output_diagnostics(handle, nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_audio_output_diagnostics(null out_diagnostics) == CHIPESTRA_E_INVALID_ARGUMENT");
    chipestra_destroy_instance(handle);
}

// Output-rate selection: the rate argument's validation, the audio-output-format
// getter's argument/state handling, and (when a device exists) that the reported
// format is self-consistent. Tolerant of "no device", like WasapiOutputAbi.
void OutputRateSelectionAbi() {
    std::printf("OutputRateSelectionAbi\n");

    Check(chipestra_get_api_version() == 7u, "chipestra_get_api_version() == 7");

    {
        const uint32_t count = chipestra_get_abi_struct_sizes(nullptr, 0);
        Check(count == 13u, "chipestra_get_abi_struct_sizes(null, 0) returns the struct count");
        uint32_t sizes[16] = {};
        Check(chipestra_get_abi_struct_sizes(sizes, 16) == count, "chipestra_get_abi_struct_sizes returns the same count with a buffer");
        Check(sizes[9] == sizeof(ChipestraTrackInfo), "chipestra_get_abi_struct_sizes lists ChipestraTrackInfo's size");
        uint32_t two[2] = {7u, 7u};
        Check(chipestra_get_abi_struct_sizes(two, 1) == count && two[0] == sizes[0] && two[1] == 7u,
              "chipestra_get_abi_struct_sizes writes no more than capacity values");
    }

    ChipestraAudioOutputFormat format{};
    Check(chipestra_get_audio_output_format(nullptr, &format) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_audio_output_format(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");

    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0);
    Check(chipestra_get_audio_output_format(handle, nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_audio_output_format(null out_format) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_get_audio_output_format(handle, &format) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_get_audio_output_format() with no output selected and nothing rejected == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_select_wasapi_shared_output(handle, 12345) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_select_wasapi_shared_output(unsupported rate 12345) == CHIPESTRA_E_INVALID_ARGUMENT");

    ChipestraResult select_result = chipestra_select_wasapi_shared_output(handle, 44100);
    if (select_result == CHIPESTRA_OK) {
        Check(chipestra_get_audio_output_format(handle, &format) == CHIPESTRA_OK,
              "chipestra_get_audio_output_format() == CHIPESTRA_OK once a WASAPI output is selected");
        Check(format.requested_rate_hz == 44100u, "format.requested_rate_hz echoes the request");
        Check(format.endpoint_rate_hz > 0 && format.channels > 0 && format.bits_per_sample > 0,
              "format reports a real endpoint rate/channels/bit depth");
        Check((format.selection_honored == 1u) == (format.endpoint_rate_hz == 44100u),
              "selection_honored is 1 exactly when the endpoint rate equals the request");
        Check(format.sample_format == CHIPESTRA_SAMPLE_FORMAT_FLOAT || format.sample_format == CHIPESTRA_SAMPLE_FORMAT_PCM,
              "an accepted endpoint is float or PCM");
    } else {
        Check(select_result == CHIPESTRA_E_INTERNAL || select_result == CHIPESTRA_E_UNSUPPORTED_FORMAT,
              "chipestra_select_wasapi_shared_output() failure is CHIPESTRA_E_INTERNAL or CHIPESTRA_E_UNSUPPORTED_FORMAT");
        if (select_result == CHIPESTRA_E_UNSUPPORTED_FORMAT) {
            Check(chipestra_get_audio_output_format(handle, &format) == CHIPESTRA_OK && format.endpoint_rate_hz > 0,
                  "the rejected format is retrievable after CHIPESTRA_E_UNSUPPORTED_FORMAT");
        }
        std::printf("  SKIP: no usable WASAPI render device; skipping the endpoint-format checks\n");
    }
    chipestra_destroy_instance(handle);
}

// Part T: MachineRegistry's own Register/Find/Enumerate/Create semantics,
// tested directly against a throwaway registry - fully deterministic, no C ABI/
// instance involved.
void MachineRegistryBehavior() {
    std::printf("MachineRegistryBehavior\n");

    MachineRegistry registry;

    MachineDefinition def1;
    def1.Id = MachineId("MACHINE_ONE");
    def1.DisplayName = "Machine One";
    def1.Category = MachineCategory::Arcade;
    def1.Variants.push_back(MachineVariant{VariantId("V1"), "Variant 1"});
    def1.Factory = [](const VariantId&, const MachineResources&) -> std::unique_ptr<IMachine> {
        return std::make_unique<TestMachine>();
    };
    registry.Register(def1);

    MachineDefinition def2;
    def2.Id = MachineId("MACHINE_TWO");
    def2.DisplayName = "Machine Two";
    def2.Category = MachineCategory::Console;
    def2.Variants.push_back(MachineVariant{VariantId("V2A"), "Variant 2A"});
    def2.Variants.push_back(MachineVariant{VariantId("V2B"), "Variant 2B"});
    def2.Factory = [](const VariantId&, const MachineResources&) -> std::unique_ptr<IMachine> {
        return std::make_unique<TestMachine>();
    };
    registry.Register(def2);

    Check(registry.Enumerate().size() == 2, "Enumerate() returns both registered definitions");

    const MachineDefinition* found = registry.Find(MachineId("MACHINE_ONE"));
    Check(found != nullptr && found->DisplayName == "Machine One", "Find() locates a registered machine by id");
    Check(registry.Find(MachineId("UNKNOWN")) == nullptr, "Find() returns nullptr for an unregistered id");

    MachineResources noResources;
    Check(registry.Create(MachineId("MACHINE_ONE"), VariantId("V1"), noResources) != nullptr,
          "Create() succeeds for a correct machine/variant pair");
    Check(registry.Create(MachineId("MACHINE_TWO"), VariantId("V2B"), noResources) != nullptr,
          "Create() succeeds for the second machine's second variant");

    Check(registry.Create(MachineId("MACHINE_ONE"), VariantId("WRONG_VARIANT"), noResources) == nullptr,
          "Create() fails for a known machine with an unknown variant (exact match only, no fuzzy match)");
    Check(registry.Create(MachineId("UNKNOWN_MACHINE"), VariantId("V1"), noResources) == nullptr,
          "Create() fails for an unknown machine id");

    bool threw = false;
    try {
        registry.Register(def1);
    } catch (const std::logic_error&) {
        threw = true;
    }
    Check(threw, "Register() rejects re-registering an already-registered MachineId");
}

// Part U: the Registry group over the C ABI, against the real
// DefaultMachineRegistry (the same machine_id goes through real registry lookup).
void MachineRegistryAbi() {
    std::printf("MachineRegistryAbi\n");

    Check(chipestra_get_machine_count() >= 1, "chipestra_get_machine_count() reports at least the default TestMachine");

    ChipestraMachineInfo info{};
    Check(chipestra_get_machine_info(0, &info) == CHIPESTRA_OK, "chipestra_get_machine_info(0) == CHIPESTRA_OK");
    Check(std::strcmp(info.machine_id, "TEST_MACHINE") == 0, "info.machine_id == \"TEST_MACHINE\"");
    Check(std::strcmp(info.category, "ARCADE") == 0, "info.category == \"ARCADE\"");
    Check(info.variant_count >= 1, "info.variant_count >= 1");
    // manufacturer is appended to ChipestraMachineInfo (fields are only ever appended);
    // TestMachine's is "Chipestra (synthetic)" (default_machine_catalog.cpp), just needs
    // to be non-empty here.
    Check(info.manufacturer[0] != '\0', "info.manufacturer is populated (appended field)");

    Check(chipestra_get_machine_info(chipestra_get_machine_count(), &info) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_get_machine_info(out-of-range index) == CHIPESTRA_E_NOT_FOUND");
    Check(chipestra_get_machine_info(0, nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_machine_info(null out_info) == CHIPESTRA_E_INVALID_ARGUMENT");

    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);

    // chipestra_get_machine_channel_count - CHIPESTRA_E_INVALID_STATE with no Machine
    // loaded yet (Created), CHIPESTRA_OK (and the real count) once one is. TestMachine
    // builds its single-entry LogicalChannels() vector at construction, and the
    // vector's size is fixed from Initialize() onward for every Machine, so this is
    // valid even while Playing (see this function's comment in chipestra_abi.h).
    uint32_t channelCount = 0;
    Check(chipestra_get_machine_channel_count(handle, &channelCount) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_get_machine_channel_count() on Created state == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_get_machine_channel_count(nullptr, &channelCount) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_machine_channel_count(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");

    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK,
          "chipestra_load_machine(TEST_MACHINE, STANDARD) == CHIPESTRA_OK");
    Check(chipestra_get_machine_channel_count(handle, &channelCount) == CHIPESTRA_OK && channelCount == 1,
          "chipestra_get_machine_channel_count() on MachineLoaded state == CHIPESTRA_OK, TestMachine has 1 channel");
    Check(chipestra_get_machine_channel_count(handle, nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_machine_channel_count(null out_count) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_unload_machine(handle) == CHIPESTRA_OK, "setup: chipestra_unload_machine() == CHIPESTRA_OK");

    Check(chipestra_load_machine(handle, "TEST_MACHINE", "WRONG_VARIANT", nullptr, 0) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_load_machine(known machine, unknown variant) == CHIPESTRA_E_NOT_FOUND");
    Check(chipestra_load_machine(handle, "NO_SUCH_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_load_machine(unknown machine, valid-looking variant) == CHIPESTRA_E_NOT_FOUND");

    chipestra_destroy_instance(handle);
}

// ALL RESET returns a channel to the Pan its Machine gave it (a channel the board wires to one side), not to the
// centre, and the Pan is still that after the Machine is reset (a track change).
void AllResetReturnsAChannelToItsDefaultPan() {
    std::printf("AllResetReturnsAChannelToItsDefaultPan\n");
    TestMachine::SetFirstChannelPanForTest(-1.0f);
    ChipestraHandle handle = nullptr;
    Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "setup: chipestra_create_instance() == CHIPESTRA_OK");
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK, "chipestra_load_machine(TEST_MACHINE) == CHIPESTRA_OK");
    TestMachine::SetFirstChannelPanForTest(0.0f);
    ChipestraLogicalChannelInfo info{};
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK && info.pan == -1.0f, "the channel starts hard left");
    Check(chipestra_set_logical_channel_pan(handle, 0, 0.5f) == CHIPESTRA_OK, "the pan is set to 0.5");
    Check(chipestra_clear_logical_channel_pan_override(handle, 0) == CHIPESTRA_OK, "ALL RESET succeeds");
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK && info.pan == -1.0f, "after ALL RESET the channel is hard left again, not centred");
    TestMachine::SetFirstChannelPanForTest(-1.0f);  // the reset builds the Machine again, with the same default
    Check(chipestra_reset_machine(handle) == CHIPESTRA_OK, "the Machine is reset (a track change)");
    TestMachine::SetFirstChannelPanForTest(0.0f);
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK && info.pan == -1.0f, "after the reset the channel is still hard left");
    Check(chipestra_unload_machine(handle) == CHIPESTRA_OK, "the Machine is unloaded");
    chipestra_destroy_instance(handle);
}

// Part V: Channel Meter group's get/set round-trip, index bounds, state gating,
// and null-argument safety - the plumbing itself, independent of whether the
// values actually reach the Mixer (Part W; the Mixer's own math is covered by
// MixerPanLaw/MixerMute).
void ChannelMeterInfoAndSettersRoundTrip() {
    std::printf("ChannelMeterInfoAndSettersRoundTrip\n");

    ChipestraHandle handle = nullptr;
    Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "setup: chipestra_create_instance() == CHIPESTRA_OK");

    // Created state: every Channel Meter function rejects before a Machine is loaded.
    ChipestraLogicalChannelInfo info{};
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_get_logical_channel_info() on Created == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_set_logical_channel_muted(handle, 0, 1) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_set_logical_channel_muted() on Created == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_set_logical_channel_pan(handle, 0, 0.5f) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_set_logical_channel_pan() on Created == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_clear_logical_channel_pan_override(handle, 0) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_clear_logical_channel_pan_override() on Created == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_set_logical_channel_gain(handle, 0, 0.5f) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_set_logical_channel_gain() on Created == CHIPESTRA_E_INVALID_STATE");
    ChipestraMasterState masterState{};
    Check(chipestra_get_master_state(handle, &masterState) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_get_master_state() on Created == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_set_master_gain(handle, 0.5f) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_set_master_gain() on Created == CHIPESTRA_E_INVALID_STATE");
    Check(chipestra_set_master_muted(handle, 1) == CHIPESTRA_E_INVALID_STATE,
          "chipestra_set_master_muted() on Created == CHIPESTRA_E_INVALID_STATE");

    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK,
          "setup: chipestra_load_machine() == CHIPESTRA_OK");

    // Defaults, straight from TestMachine's LogicalChannel aggregate-init
    // (test_machine.h): Mute=false, Pan=0, Gain=1.0, Peak=RMS=0 (nothing
    // rendered yet).
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK,
          "chipestra_get_logical_channel_info(0) on MachineLoaded == CHIPESTRA_OK");
    Check(info.channel_id == 0, "info.channel_id == TestMachine::kChannelId");
    Check(std::strcmp(info.device_name, "TEST_MACHINE") == 0, "info.device_name == \"TEST_MACHINE\"");
    Check(std::strcmp(info.channel_name, "Channel 0") == 0, "info.channel_name == \"Channel 0\"");
    Check(info.muted == 0, "info.muted defaults to false");
    Check(info.pan == 0.0f, "info.pan defaults to 0.0 (center)");
    Check(info.gain == 1.0f, "info.gain defaults to 1.0 (unity)");
    Check(info.peak == 0.0f && info.rms == 0.0f, "info.peak/rms are 0 before any render");
    Check(info.peak_left == 0.0f && info.peak_right == 0.0f && info.rms_left == 0.0f && info.rms_right == 0.0f,
          "info.peak_left/peak_right/rms_left/rms_right are 0 before any render");

    // Round-trip the setters.
    Check(chipestra_set_logical_channel_muted(handle, 0, 1) == CHIPESTRA_OK, "chipestra_set_logical_channel_muted(0, true) == CHIPESTRA_OK");
    Check(chipestra_set_logical_channel_pan(handle, 0, -0.75f) == CHIPESTRA_OK, "chipestra_set_logical_channel_pan(0, -0.75) == CHIPESTRA_OK");
    Check(chipestra_set_logical_channel_gain(handle, 0, 0.25f) == CHIPESTRA_OK, "chipestra_set_logical_channel_gain(0, 0.25) == CHIPESTRA_OK");
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK, "re-read: chipestra_get_logical_channel_info() == CHIPESTRA_OK");
    Check(info.muted == 1, "re-read: muted reflects the setter");
    Check(info.pan == -0.75f, "re-read: pan reflects the setter");
    Check(info.gain == 0.25f, "re-read: gain reflects the setter");

    // chipestra_clear_logical_channel_pan_override resets Pan to center
    // (TestMachine has no auto-sync mechanism to resume, so 0.0 is the only
    // observable post-clear value at the ABI level; the auto-sync-resumes case is
    // covered by XBoardMachineChannelPanAutoSyncsUnlessOverridden).
    Check(chipestra_clear_logical_channel_pan_override(handle, 0) == CHIPESTRA_OK, "chipestra_clear_logical_channel_pan_override(0) == CHIPESTRA_OK");
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK, "re-read after clear: chipestra_get_logical_channel_info() == CHIPESTRA_OK");
    Check(info.pan == 0.0f, "re-read after clear: pan reset to center");

    // Master section round-trip.
    Check(chipestra_get_master_state(handle, &masterState) == CHIPESTRA_OK, "chipestra_get_master_state() on MachineLoaded == CHIPESTRA_OK");
    Check(masterState.gain == 1.0f && masterState.muted == 0, "master defaults: gain=1.0, unmuted");
    Check(chipestra_set_master_gain(handle, 0.4f) == CHIPESTRA_OK, "chipestra_set_master_gain(0.4) == CHIPESTRA_OK");
    Check(chipestra_set_master_muted(handle, 1) == CHIPESTRA_OK, "chipestra_set_master_muted(true) == CHIPESTRA_OK");
    Check(chipestra_get_master_state(handle, &masterState) == CHIPESTRA_OK, "re-read: chipestra_get_master_state() == CHIPESTRA_OK");
    Check(masterState.gain == 0.4f, "re-read: master gain reflects the setter");
    Check(masterState.muted == 1, "re-read: master muted reflects the setter");

    // Index out of range (TestMachine has exactly 1 channel, index 0).
    Check(chipestra_get_logical_channel_info(handle, 1, &info) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_get_logical_channel_info(1) == CHIPESTRA_E_NOT_FOUND (only index 0 exists)");
    Check(chipestra_set_logical_channel_muted(handle, 1, 0) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_set_logical_channel_muted(1) == CHIPESTRA_E_NOT_FOUND");
    Check(chipestra_set_logical_channel_pan(handle, 1, 0.0f) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_set_logical_channel_pan(1) == CHIPESTRA_E_NOT_FOUND");
    Check(chipestra_clear_logical_channel_pan_override(handle, 1) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_clear_logical_channel_pan_override(1) == CHIPESTRA_E_NOT_FOUND");
    Check(chipestra_set_logical_channel_gain(handle, 1, 1.0f) == CHIPESTRA_E_NOT_FOUND,
          "chipestra_set_logical_channel_gain(1) == CHIPESTRA_E_NOT_FOUND");

    // Null-argument safety.
    Check(chipestra_get_logical_channel_info(nullptr, 0, &info) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_logical_channel_info(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_get_logical_channel_info(handle, 0, nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_logical_channel_info(null out_info) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_set_logical_channel_muted(nullptr, 0, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_set_logical_channel_muted(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_set_logical_channel_pan(nullptr, 0, 0.0f) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_set_logical_channel_pan(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_clear_logical_channel_pan_override(nullptr, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_clear_logical_channel_pan_override(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_set_logical_channel_gain(nullptr, 0, 0.0f) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_set_logical_channel_gain(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_get_master_state(nullptr, &masterState) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_master_state(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_get_master_state(handle, nullptr) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_get_master_state(null out_state) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_set_master_gain(nullptr, 1.0f) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_set_master_gain(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");
    Check(chipestra_set_master_muted(nullptr, 0) == CHIPESTRA_E_INVALID_ARGUMENT,
          "chipestra_set_master_muted(null handle) == CHIPESTRA_E_INVALID_ARGUMENT");

    chipestra_unload_machine(handle);
    chipestra_destroy_instance(handle);
}

// Part W: Channel Meter/master values actually reach the real Mixer output during
// Playing, observed through chipestra_get_master_state's L/R meter (the only
// sample-content window the public ABI exposes). The pipeline's own math is
// covered by MixerPanLaw and TestMachineToMixerIntegration; this proves the
// Channel Meter/master ABI plumbing reaches that same pipeline.
// A new command starts a new song: the channel level readings (peak/rms/source_peak) are only rewritten
// by the next rendered block, so chipestra_send_command must clear the previous song's values - else the
// auto-stop-by-silence check takes them for the new song's sound.
void SendCommandClearsChannelLevelReadings() {
    std::printf("SendCommandClearsChannelLevelReadings\n");

    ChipestraHandle handle = nullptr;
    Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "setup: chipestra_create_instance() == CHIPESTRA_OK");
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK, "setup: chipestra_load_machine() == CHIPESTRA_OK");
    Check(chipestra_select_null_output(handle) == CHIPESTRA_OK, "setup: chipestra_select_null_output() == CHIPESTRA_OK");
    Check(chipestra_start_audio_output(handle) == CHIPESTRA_OK, "setup: chipestra_start_audio_output() == CHIPESTRA_OK");
    Check(chipestra_start_playback(handle) == CHIPESTRA_OK, "setup: chipestra_start_playback() == CHIPESTRA_OK");
    Check(WaitForSubmittedFrames(handle, Mixer::kBlockSizeFrames * 3, 2000), "setup: playback renders a few blocks");
    Check(chipestra_stop_playback(handle) == CHIPESTRA_OK, "setup: chipestra_stop_playback() == CHIPESTRA_OK");

    ChipestraLogicalChannelInfo info{};
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK, "before: info == CHIPESTRA_OK");
    Check(info.peak > 0.0f && info.peak_left > 0.0f && info.source_peak > 0.0f, "(precondition) the rendered song left nonzero level readings");

    Check(chipestra_send_command(handle, 2, 0x11, 0) == CHIPESTRA_OK, "chipestra_send_command() == CHIPESTRA_OK");
    Check(chipestra_get_logical_channel_info(handle, 0, &info) == CHIPESTRA_OK, "after: info == CHIPESTRA_OK");
    Check(info.peak == 0.0f && info.rms == 0.0f && info.peak_left == 0.0f && info.peak_right == 0.0f &&
              info.rms_left == 0.0f && info.rms_right == 0.0f && info.source_peak == 0.0f,
          "a new command clears the previous song's level readings (peak/rms/L/R/source_peak all 0)");

    Check(chipestra_stop_audio_output(handle) == CHIPESTRA_OK, "teardown: chipestra_stop_audio_output() == CHIPESTRA_OK");
    Check(chipestra_unload_machine(handle) == CHIPESTRA_OK, "teardown: chipestra_unload_machine() == CHIPESTRA_OK");
    chipestra_destroy_instance(handle);
}

void ChannelMeterAndMasterAffectMixedOutput() {
    std::printf("ChannelMeterAndMasterAffectMixedOutput\n");

    ChipestraHandle handle = nullptr;
    Check(chipestra_create_instance(&handle) == CHIPESTRA_OK, "setup: chipestra_create_instance() == CHIPESTRA_OK");
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK, "setup: chipestra_load_machine() == CHIPESTRA_OK");
    Check(chipestra_select_null_output(handle) == CHIPESTRA_OK, "setup: chipestra_select_null_output() == CHIPESTRA_OK");
    Check(chipestra_start_audio_output(handle) == CHIPESTRA_OK, "setup: chipestra_start_audio_output() == CHIPESTRA_OK");
    Check(chipestra_start_playback(handle) == CHIPESTRA_OK, "setup: chipestra_start_playback() == CHIPESTRA_OK");

    // Waits for at least `extraBlocks` more blocks beyond whatever has
    // already been submitted, so the next chipestra_get_master_state() read is
    // guaranteed to reflect a block rendered *after* the parameter change
    // that was just made (not a stale one from before it).
    auto waitForFreshBlocks = [&](int extraBlocks) -> bool {
        ChipestraAudioOutputDiagnostics diagnostics{};
        chipestra_get_audio_output_diagnostics(handle, &diagnostics);
        const std::uint64_t target = diagnostics.submitted_frame_count + Mixer::kBlockSizeFrames * static_cast<std::uint64_t>(extraBlocks);
        return WaitForSubmittedFrames(handle, target, 2000);
    };

    // Baseline (pan=0/gain=1.0 defaults): TestMachine's first sample is 0.5,
    // halved by Mixer's pan=0 law to 0.25 on each side (matches
    // TestMachineToMixerIntegration's kExpectedPattern[0]), so peak_left/peak_right
    // should each read ~0.25 (the block may start mid-pattern, but peak is still
    // bounded by the pattern's max magnitude, 0.5*0.5=0.25).
    Check(waitForFreshBlocks(2), "baseline: playback renders fresh blocks");
    ChipestraMasterState state{};
    Check(chipestra_get_master_state(handle, &state) == CHIPESTRA_OK, "baseline: chipestra_get_master_state() == CHIPESTRA_OK");
    Check(NearlyEqual(state.peak_left, 0.25f) && NearlyEqual(state.peak_right, 0.25f),
          "baseline: peak_left/peak_right match TestMachine+Mixer's known pan=0 pattern (~0.25)");

    // With a single channel, its own per-channel L/R peak should match the master
    // L/R meter exactly at this point (nothing else in the mix, no master-stage
    // gain applied yet).
    ChipestraLogicalChannelInfo channelInfo{};
    Check(chipestra_get_logical_channel_info(handle, 0, &channelInfo) == CHIPESTRA_OK,
          "baseline: chipestra_get_logical_channel_info() == CHIPESTRA_OK");
    Check(NearlyEqual(channelInfo.peak_left, 0.25f) && NearlyEqual(channelInfo.peak_right, 0.25f),
          "baseline: info.peak_left/peak_right match the same pan=0 pattern (~0.25) as the master meter");

    // Channel gain: halving LogicalChannel::Gain halves the mixed peak.
    Check(chipestra_set_logical_channel_gain(handle, 0, 0.5f) == CHIPESTRA_OK, "chipestra_set_logical_channel_gain(0, 0.5) == CHIPESTRA_OK");
    Check(waitForFreshBlocks(2), "after channel gain change: playback renders fresh blocks");
    Check(chipestra_get_master_state(handle, &state) == CHIPESTRA_OK, "after channel gain change: chipestra_get_master_state() == CHIPESTRA_OK");
    Check(NearlyEqual(state.peak_left, 0.125f) && NearlyEqual(state.peak_right, 0.125f),
          "channel gain: halving Gain halves the real mixed peak (0.25 -> 0.125)");

    // source_peak is the sound before the user's Mute/Gain/Pan, so it does not
    // follow the Gain change above (peak does), and survives Mute.
    ChipestraLogicalChannelInfo halfGainInfo{};
    Check(chipestra_get_logical_channel_info(handle, 0, &halfGainInfo) == CHIPESTRA_OK,
          "v4: chipestra_get_logical_channel_info() after gain change == CHIPESTRA_OK");
    Check(NearlyEqual(halfGainInfo.source_peak, channelInfo.source_peak) && halfGainInfo.source_peak > 0.1f,
          "v4: info.source_peak is unchanged by the channel Gain (the baseline value, nonzero)");
    Check(NearlyEqual(channelInfo.source_peak, 0.5f),
          "v4: info.source_peak is the raw pre-pan sample peak (0.5) while peak_left is the post-pan 0.25");
    Check(chipestra_set_logical_channel_muted(handle, 0, 1) == CHIPESTRA_OK, "v4: mute channel 0");
    Check(waitForFreshBlocks(2), "v4: after mute: playback renders fresh blocks");
    ChipestraLogicalChannelInfo mutedInfo{};
    Check(chipestra_get_logical_channel_info(handle, 0, &mutedInfo) == CHIPESTRA_OK, "v4: info while muted == CHIPESTRA_OK");
    Check(mutedInfo.peak_left == 0.0f && NearlyEqual(mutedInfo.source_peak, channelInfo.source_peak),
          "v4: muting zeroes peak_left but source_peak still reports the song's sound");
    Check(chipestra_set_logical_channel_muted(handle, 0, 0) == CHIPESTRA_OK, "v4: unmute channel 0");
    Check(waitForFreshBlocks(2), "v4: after unmute: playback renders fresh blocks");

    // Channel pan: full-left (-1) sends everything to the left channel only
    // (Mixer's linear pan law, MixerPanLaw's own -1.0 case: right ch = 0).
    Check(chipestra_set_logical_channel_pan(handle, 0, -1.0f) == CHIPESTRA_OK, "chipestra_set_logical_channel_pan(0, -1.0) == CHIPESTRA_OK");
    Check(waitForFreshBlocks(2), "after pan change: playback renders fresh blocks");
    Check(chipestra_get_master_state(handle, &state) == CHIPESTRA_OK, "after pan change: chipestra_get_master_state() == CHIPESTRA_OK");
    Check(NearlyEqual(state.peak_right, 0.0f), "channel pan: full-left pan silences the right channel entirely");
    Check(state.peak_left > 0.0f, "channel pan: left channel still carries the (gain-halved) signal");

    // The same full-left pan is directly observable per-channel too, proving the
    // L/R split is tracked per source channel and not just reconstructible from
    // the (single-channel) master meter.
    Check(chipestra_get_logical_channel_info(handle, 0, &channelInfo) == CHIPESTRA_OK,
          "after pan change: chipestra_get_logical_channel_info() == CHIPESTRA_OK");
    Check(NearlyEqual(channelInfo.peak_right, 0.0f), "channel pan: info.peak_right is silenced by full-left pan");
    Check(channelInfo.peak_left > 0.0f, "channel pan: info.peak_left still carries the signal");

    // Channel mute: reported as a completely silent block.
    Check(chipestra_set_logical_channel_muted(handle, 0, 1) == CHIPESTRA_OK, "chipestra_set_logical_channel_muted(0, true) == CHIPESTRA_OK");
    Check(waitForFreshBlocks(2), "after channel mute: playback renders fresh blocks");
    Check(chipestra_get_master_state(handle, &state) == CHIPESTRA_OK, "after channel mute: chipestra_get_master_state() == CHIPESTRA_OK");
    Check(state.peak_left == 0.0f && state.peak_right == 0.0f, "channel mute: silences the real mixed output exactly");

    // Restore channel state, then exercise the master stage independently.
    Check(chipestra_set_logical_channel_muted(handle, 0, 0) == CHIPESTRA_OK, "restore: unmute channel 0");
    Check(chipestra_set_logical_channel_pan(handle, 0, 0.0f) == CHIPESTRA_OK, "restore: re-center channel 0's pan");
    Check(chipestra_set_logical_channel_gain(handle, 0, 1.0f) == CHIPESTRA_OK, "restore: reset channel 0's gain to unity");

    // Master gain: a second, independent multiplicative stage after MixBlock.
    Check(chipestra_set_master_gain(handle, 0.5f) == CHIPESTRA_OK, "chipestra_set_master_gain(0.5) == CHIPESTRA_OK");
    Check(waitForFreshBlocks(2), "after master gain change: playback renders fresh blocks");
    Check(chipestra_get_master_state(handle, &state) == CHIPESTRA_OK, "after master gain change: chipestra_get_master_state() == CHIPESTRA_OK");
    Check(NearlyEqual(state.peak_left, 0.125f) && NearlyEqual(state.peak_right, 0.125f),
          "master gain: 0.5 halves the restored ~0.25 baseline peak to ~0.125");

    // Master mute: silences the final output regardless of channel state.
    Check(chipestra_set_master_muted(handle, 1) == CHIPESTRA_OK, "chipestra_set_master_muted(true) == CHIPESTRA_OK");
    Check(waitForFreshBlocks(2), "after master mute: playback renders fresh blocks");
    Check(chipestra_get_master_state(handle, &state) == CHIPESTRA_OK, "after master mute: chipestra_get_master_state() == CHIPESTRA_OK");
    Check(state.peak_left == 0.0f && state.peak_right == 0.0f, "master mute: silences the real mixed output exactly");

    chipestra_stop_playback(handle);
    chipestra_stop_audio_output(handle);
    chipestra_unload_machine(handle);
    chipestra_destroy_instance(handle);
}

void RunMegaDriveTests() {
    RUN_TEST(MegaDriveCartridgeDecodingAndDriverConfig);
    RUN_TEST(MegaDriveCartridgeFileLayouts);
    RUN_TEST(MegaDriveCompressedDriverSongsAndConstants);
    RUN_TEST(MegaDriveInterruptIsOneScanlineLongAndLostWhenDisabled);
    RUN_TEST(MegaDriveRegionSetsTheClocksAndTheFrame);
    RUN_TEST(MegaDriveRegionListSelectsOneRegion);
    RUN_TEST(MegaDriveYm2612StatusShowsBusyAfterADataWrite);
    RUN_TEST(MegaDriveBankRegisterAndChipPorts);
    RUN_TEST(MegaDriveSwitchingStartsAfresh);
    RUN_TEST(MegaDriveViaDefinitionXmlMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDriveSorcerianMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDriveTimeTraxMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDriveVoicesPlayTheSameSamplesAsTheOriginal);
    RUN_TEST(MegaDriveSwitchTimeReport);
    RUN_TEST(MegaDriveRestoredStateSoundsLikeTheWarmUp);
    RUN_TEST(MegaDriveVoiceEndsInSilence);
    RUN_TEST(MegaDriveSongSoundsFromTheRequestOn);
    RUN_TEST(MegaDrive68kDriverConfigIsParsedAndChecked);
    RUN_TEST(MegaDrive68kSyntheticDriverRunsAndRequestsReachTheChips);
    RUN_TEST(MegaDrive68kCallRequestsReachTheGamesRoutines);
    RUN_TEST(MegaDrive68kRequestCanNameAByteOfTheGamesRam);
    RUN_TEST(MegaDrive68kZ80ResetCanBeReleasedAtTheStart);
    RUN_TEST(MegaDrive68kBusRulesBetweenTheCpus);
    RUN_TEST(MegaDrive68kZ80StartsWhenItsResetIsReleased);
    RUN_TEST(MegaDrive68kRealCartridgeMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDrive68kBattleManiaReplayMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDrive68kBattleMania2ReplayMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDrive68kGauntlet4ReplayMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDrive68kPhantasyStar4ReplayMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDrive68kGamesOwnHandlersHorizontalInterruptsAndPointerRequests);
    RUN_TEST(MegaDrive68kStarCruiserReplayMatchesTheOriginalsChipWrites);
    RUN_TEST(MegaDrive68kSuper32xGamesPlayFromTheMegaDriveSide);
    RUN_TEST(Super32xGamesShowThePwmChannelsToo);
    RUN_TEST(MegaDrive68kStellarSoundRoutineRunsInFiveOfEverySixFrames);
    RUN_TEST(MegaDrive68kVirtuaRacingDeluxeKeepsTheTempoOfTheOriginal);
}

}  // namespace

int main() {
    // Unbuffered stdout: if a check ever hard-crashes the process (rather
    // than just failing), the last line printed is the test it died in
    // instead of being lost in a stale buffer.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // CHIPESTRA_TEST_GROUP=cps1 runs only the CPS-1 and Mega System 1 tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "cps1") {
        Cps1MachineHandsEachCommandToTheSoundProgramForOneFrame();
        Cps1MachineBanksTheProgramAndRoutesTheChannels();
        Cps1MachineRealRomMatchesTheOriginal();
        Megasys1MachineHandsEachCommandToTheSoundProgramWithAnInterrupt();
        Megasys1MachineRoutesTheChannels();
        Megasys1MachineRealRomMatchesTheOriginal();
        Capcom2203MachineInterruptsTheSoundProgramFourTimesAFrame();
        Capcom2203MachineRoutesTheChannels();
        Capcom2203MachineRealRomMatchesTheOriginal();
        AyBoardsHandCommandsToTheSoundProgram();
        AyBoardsRealRomMatchesTheOriginal();
        BionicCommandoHandsOneCommandToAFrame();
        BionicCommandoRealRomMatchesTheOriginal();
        std::printf(g_failures == 0 ? "native lifecycle tests (CPS-1 only): all checks passed\n" : "native lifecycle tests (CPS-1 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=system1 runs only the Namco System 1 comparisons with the original.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "system1") {
        NamcoSystem1MatchesTheOriginalWrites();
        std::printf(g_failures == 0 ? "native lifecycle tests (System 1 only): all checks passed\n" : "native lifecycle tests (System 1 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=megadrive runs only the Mega Drive tests (a shorter run while working on them).
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "starcruiser") {
        MegaDrive68kStarCruiserReplayMatchesTheOriginalsChipWrites();
        MegaDrive68kSuper32xGamesPlayFromTheMegaDriveSide();
    Super32xGamesShowThePwmChannelsToo();
        MegaDrive68kStellarSoundRoutineRunsInFiveOfEverySixFrames();
        MegaDrive68kVirtuaRacingDeluxeKeepsTheTempoOfTheOriginal();
        std::printf(g_failures == 0 ? "native lifecycle tests (Star Cruiser only): all checks passed\n" : "native lifecycle tests (Star Cruiser only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=ninjaw runs only the machine tests of the Ninja Warriors mixes.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "ninjaw") {
        NinjaWarriorsMachineRoutingCountsTheOutputBitsOfEachChannel();
        NinjaWarriorsMachineFollowsThePanControlPorts();
        NinjaWarriorsMachineTaitoF2MixSendsEachChipOutputToItsOwnSpeaker();
        NinjaWarriorsMachineTaitoF2MixRemovesTheSsgRestingDc();
        std::printf(g_failures == 0 ? "native lifecycle tests (Ninja Warriors only): all checks passed\n" : "native lifecycle tests (Ninja Warriors only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=taitoym2610 runs only the comparison of the Taito YM2610 games with the original.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "taitoym2610") {
        TaitoYm2610RealRomWritesMatchTheOriginal();
        Z80Ym2610MachineHandsTheCommandToTheSoundProgramAndBanks();
        Z80Ym2610PsikyoPowerOnSampleDoesNotSoundAfterTheBoot();
        std::printf(g_failures == 0 ? "native lifecycle tests (Taito YM2610 only): all checks passed\n" : "native lifecycle tests (Taito YM2610 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=segapcm runs only the comparison of the Sega PCM boards with the original.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "segapcm") {
        SegaPcmBoardRealRomWritesMatchTheOriginal();
        SegaPcmBoardRealRomTurboOutRunRequestsEachSongOnce();
        SegaPcmBoardRealRomGlocSongsMatchTheOriginal();
        XBoardRealRomSuperMonacoGpMatchesTheOriginal();
        std::printf(g_failures == 0 ? "native lifecycle tests (Sega PCM boards only): all checks passed\n" : "native lifecycle tests (Sega PCM boards only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=hangon runs only the comparison of the Hang-On sound board with the original.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "hangon") {
        HangOnBoardRealRomWritesMatchTheOriginal();
        std::printf(g_failures == 0 ? "native lifecycle tests (Hang-On only): all checks passed\n" : "native lifecycle tests (Hang-On only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=tceptor runs only the Namco Thunder Ceptor board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "tceptor") {
        NamcoTceptorMachineIsRegistered();
        NamcoTceptorRealRomEveryListedTrackSounds();
        NamcoTceptorRealRomSwitchingSongsMatchesAFreshMachine();
        NamcoTceptorMatchesTheOriginalWrites();
        NamcoTceptorSecondPortMatchesTheOriginalDacWrites();
        NamcoTceptorDacIsIdleWhileASongPlays();
        NamcoTceptorNameEntrySongKeepsRunning();
        std::printf(g_failures == 0 ? "native lifecycle tests (Thunder Ceptor only): all checks passed\n" : "native lifecycle tests (Thunder Ceptor only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=system2 runs only the Namco System 2 / System 21 board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "system2") {
        NamcoSystem2MachineIsRegistered();
        NamcoSystem2RealRomEveryListedTrackSounds();
        NamcoSystem2RealRomEffectsSoundThroughTheC140();
        NamcoSystem2RealRomSwitchingSongsMatchesAFreshMachine();
        NamcoSystem2MatchesTheOriginalWrites();
        NamcoSystem2BurningForceAndDragonSaberMatchTheOriginalWrites();
        NamcoSystem21SuzukaEffectsMatchTheOriginalWrites();
        NamcoSystem21SuzukaRaceMusicMatchesTheOriginalWrites();
        std::printf(g_failures == 0 ? "native lifecycle tests (System 2 only): all checks passed\n" : "native lifecycle tests (System 2 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=nb1 runs only the Namco NB-1 board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "nb1") {
        NamcoNb1MachineIsRegistered();
        NamcoNb1RealRomEveryListedTrackSounds();
        NamcoNb1RealRomSwitchingSongsMatchesAFreshMachine();
        NamcoNb1MatchesTheOriginalWrites();
        NamcoNb1KeepsTheOriginalsTempo();
        std::printf(g_failures == 0 ? "native lifecycle tests (NB-1 only): all checks passed\n" : "native lifecycle tests (NB-1 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=na1 runs only the Namco NA-1 board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "na1") {
        NamcoNa1MachineIsRegistered();
        NamcoNa1RealRomListedSongsSound();
        NamcoNa1RealRomSwitchingSongsMatchesAFreshMachine();
        NamcoNa1RealRomEveryChangeOfRequestSoundsAsOnAFreshMachine();
        NamcoNa1RealRomStopSilencesTheSong();
        NamcoNa1RealRomSongsKeepPlayingPastTenSeconds();
        NamcoNa1RealRomTheGameWritesNoRequestsWhileASongPlays();
        NamcoNa1MatchesTheOriginalWrites();
        M37702IdleLoopSkippingMatchesStepping();
        std::printf(g_failures == 0 ? "native lifecycle tests (NA-1 only): all checks passed\n" : "native lifecycle tests (NA-1 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=mappy runs only the Namco Mappy-family board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "mappy") {
        NamcoMappyMachinesAreRegistered();
        NamcoMappyRealRomRequestsSoundAtOnce();
        NamcoMappyRealRomSwitchingRequestsMatchesAFreshMachine();
        NamcoMappyToypopMatchesTheOriginalSoundTest();
        NamcoMappyLibbleRabbleMatchesTheOriginalSoundTest();
        NamcoMappyMappyMatchesTheOriginalSoundTest();
        NamcoMappyTowerOfDruagaMatchesTheOriginalSoundTest();
        NamcoMappyGrobdaMatchesTheOriginalSoundTest();
        NamcoMappyGaplusMatchesTheOriginalSoundTest();
        NamcoRequestHoldEndsARepeatingTune();
        std::printf(g_failures == 0 ? "native lifecycle tests (Mappy only): all checks passed\n" : "native lifecycle tests (Mappy only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=polepos runs only the Namco Pole Position board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "polepos") {
        NamcoPoleposMb88xxExecutesTheBasicInstructions();
        NamcoPoleposMb88xxTakesTheExternalInterruptOnTheRisingEdge();
        NamcoPoleposMachinesAreRegistered();
        NamcoPoleposRealRomRequestsSoundAtOnce();
        NamcoPoleposRealRomSwitchingRequestsMatchesAFreshMachine();
        NamcoPoleposRealRomMatchesTheOriginalWrites();
        std::printf(g_failures == 0 ? "native lifecycle tests (Pole Position only): all checks passed\n" : "native lifecycle tests (Pole Position only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=pacman runs only the Namco Pac-Man-family board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "pacman") {
        NamcoPacmanMachinesAreRegistered();
        NamcoPacmanRealRomRequestsSoundAtOnce();
        NamcoPacmanRealRomSwitchingRequestsMatchesAFreshMachine();
        NamcoPacmanTunesMatchTheOriginalGame();
        NewRallyXTune3DoesNotDependOnWhatSoundedBefore();
        return 0;
    }

    // CHIPESTRA_TEST_GROUP=galaga runs only the Namco Galaga-family board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "galaga") {
        NamcoGalagaMachineIsRegistered();
        NamcoGalagaDriverConfigIsChecked();
        NamcoGalagaRealRomRequestsSoundAtOnce();
        NamcoGalagaRealRomSwitchingRequestsMatchesAFreshMachine();
        NamcoGalagaDigDugMatchesTheOriginalWrites();
        NamcoGalagaXeviousMatchesTheOriginalWrites();
        NamcoGalagaXeviousRepeatedTuneMatchesTheOriginalWrites();
        NamcoGalagaDigDugWalkingTuneAndHurryUpMatchTheOriginalSoundTest();
        NamcoGalagaBosconianMatchesTheOriginalWrites();
        NamcoGalagaBosconianMatchesTheOriginalLevels();
        NamcoGalagaXeviousNoiseMatchesTheOriginalLevels();
        std::printf(g_failures == 0 ? "native lifecycle tests (Galaga only): all checks passed\n" : "native lifecycle tests (Galaga only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=system86 runs only the Namco System 86 board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "system86") {
        NamcoSystem86MachinesAreRegistered();
        NamcoSystem86RealRomEveryListedTrackSounds();
        NamcoSystem86RealRomSwitchingSongsMatchesAFreshMachine();
        NamcoSystem86MatchesTheOriginalWrites();
        std::printf(g_failures == 0 ? "native lifecycle tests (System 86 only): all checks passed\n" : "native lifecycle tests (System 86 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=cus60 runs only the Namco CUS60 board tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "cus60") {
        NamcoCus60MachinesAreRegistered();
        NamcoCus60RealRomSongsSoundAtOnce();
        NamcoCus60RealRomSwitchingSongsMatchesAFreshMachine();
        NamcoCus60RealRomChannelsFollowTheLeftVolumeOnly();
        NamcoCus60RealRomRepeatedRequestKeepsTheSongLooping();
        NamcoCus60PacLandMatchesTheOriginalWrites();
        std::printf(g_failures == 0 ? "native lifecycle tests (CUS60 only): all checks passed\n" : "native lifecycle tests (CUS60 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=playbackfault runs only the playback thread's exception record tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "playbackfault") {
        PlaybackPumpStopsRenderingAfterThreeExceptionsInARow();
        PlaybackFaultIsReportedThroughTheCAbi();
        PlaybackPumpWithALeadRendersAheadOfRealTime();
        PlaybackPumpPauseWaitsForTheBlockInProgress();
        std::printf(g_failures == 0 ? "native lifecycle tests (playback fault only): all checks passed\n" : "native lifecycle tests (playback fault only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=model2scsp runs only the Model 2 sound board (68000 + SCSP) tests.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "model2scsp") {
        Model2ScspMachineIsRegisteredAndPlaysFromRealRoms();
        Model2ScspMachineBuildsTheMessageOfATrackAndItsSet();
        ScspWritesAfterTheDelayAddressTableAreIgnored();
        ScspDspDoesNotPassTheWrittenMemsWordOnInTheSameStep();
        Model2ScspViaDefinitionXmlRealRomMatchesTheOriginal();
        Model3MachineIsRegisteredAndBuildsTheMessageOfATrack();
        Model3ViaDefinitionXmlRealRomMatchesTheOriginal();
        Model3DigitalSoundBoardsStartTheirMusicSoonAfterTheRequest();
        std::printf(g_failures == 0 ? "native lifecycle tests (Model 2 SCSP only): all checks passed\n" : "native lifecycle tests (Model 2 SCSP only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=playerswitch runs only the all-machines player-order test.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "playerswitch") {
        EveryMachineKeepsPlayingThroughTheCAbiAfterSwitchesAndReset();
        ManyGameSwitchesOverTheEndpointKeepTheOverflowAndTheResourcesFlat();
        SelectingATrackWhilePausedStartsTheNewSongFromAFreshPipeline();
        std::printf(g_failures == 0 ? "native lifecycle tests (player switch only): all checks passed\n" : "native lifecycle tests (player switch only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=pauseswitch runs only the selection-while-paused test.
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "pauseswitch") {
        SelectingATrackWhilePausedStartsTheNewSongFromAFreshPipeline();
        std::printf(g_failures == 0 ? "native lifecycle tests (pause switch only): all checks passed\n" : "native lifecycle tests (pause switch only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    // CHIPESTRA_TEST_GROUP=spaceharrier runs only the Space Harrier sound board tests (Space Harrier).
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "spaceharrier") {
        SegaPcmDiscreteRegistersAndPlayback();
        SpaceHarrierMachineRegisteredInDefaultCatalog();
        SpaceHarrierRomLayoutAssemblesTheImages();
        SpaceHarrierMachineSyntheticBusWiring();
        SpaceHarrierMachineSwitchRestartsFromPowerOn();
        SpaceHarrierViaDefinitionXmlRealRomBringUp();
        SpaceHarrierViaDefinitionXmlRealRomPlaysEverySong();
        SpaceHarrierReplayMatchesTheOriginalBoard();
        HangOnBoardRealRomWritesMatchTheOriginal();
        SpaceHarrierSongSwitchThroughTheCAbiKeepsPlaying();
        SfSongSwitchThroughTheCAbiKeepsPlaying();
        std::printf(g_failures == 0 ? "native lifecycle tests (Space Harrier only): all checks passed\n" : "native lifecycle tests (Space Harrier only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "model1") {
        Model1MachineRegisteredInDefaultCatalog();
        Model1DriverConfigIsParsedAndChecked();
        MultiPcmAdapterPlaysAnEightBitSampleAndFollowsItsRegisters();
        MultiPcmAdapterPanTableFollowsTheChip();
        Model1MachineSerialPortDeliversTheBytesToTheProgram();
        Model1MachineMultiPcmWritesAndSampleBanksReachTheChips();
        Model1MachineSendsATrackAndRestartsForTheNextOne();
        Model1MachineYmChannelsCarryNoDirectCurrent();
        Model1MachineIdleVoiceAloneIsJudgedAsTheEndOfTheSong();
        Model1MachineVoiceBelowTotalLevel127KeepsTheSongGoing();
        LevelMatchingGainRaisesAndLowersTheMix();
        LevelMatchingLimiterKeepsTheMixBelowFullScale();
        LevelMatchingLimiterIsDeterministicAndLeavesQuietSignalsAlone();
        LevelMatchingRampSwitchesWithoutAStepAndEndsInBypass();
        LevelMatchingDoesNotChangeTheSongEndJudgement();
        LevelMatchingGameDefinitionAttributeAndAbiFunction();
        Model1ViaDefinitionXmlRealRomMatchesTheOriginal();
        Model2DaytonaViaDefinitionXmlRealRomMatchesTheOriginal();
        std::printf(g_failures == 0 ? "native lifecycle tests (Model 1 only): all checks passed\n" : "native lifecycle tests (Model 1 only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "megadrive") {
        RunMegaDriveTests();
        std::printf(g_failures == 0 ? "native lifecycle tests (Mega Drive only): all checks passed\n" : "native lifecycle tests (Mega Drive only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    if (const char* group = std::getenv("CHIPESTRA_TEST_GROUP"); group != nullptr && std::string_view(group) == "32x") {
        Sh2CycleCountsPerInstruction();
        Sh7604DivideUnit();
        Sega32xPwmOutputFilterIsTheBoardsInputNetwork();
        Sega32xPwmMixerFiltersAreTheBoardsCircuit();
        Sh7604DmaController();
        Sega32xPwmDriverConfigIsParsedAndChecked();
        Sega32xPwmMachinePlaysTheGamesSamples();
        Sega32xPwmMachineRunsFasterThanRealTime();
        Sega32xMusicMachinePlaysBothUnits();
        Sega32xMusicMachinePlaysTheStartJinglesOfTheMaster();
        Sega32xZ80MachineSendsTheEventsOfTheOriginal();
    Sega32xMusicMachineHandsTheDriversSamplesToThePwmUnit();
    Sega32xMusicMachineTellsTheSlaveTheZ80DriversRequests();
    Sega32xZ80DriverTempoMatchesTheOriginal();
    Sega32xStarWarsArcadeMatchesTheOriginal();
    Sega32xStarWarsArcadePwmMatchesTheOriginal();
    Sega32xSpaceHarrierLogoMatchesTheOriginal();
    Sega32xAfterBurnerLogoMatchesTheOriginal();
        Sega32xZ80GamePlaysItsSongs();
        Sega32xMusicMachineMatchesTheGamesSongWrites();
        std::printf(g_failures == 0 ? "native lifecycle tests (32X only): all checks passed\n" : "native lifecycle tests (32X only): %d check(s) FAILED\n", g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    RUN_TEST(TestMachineDeterminism);
    RUN_TEST(TestMachineManyChannelVariants);
    RUN_TEST(AbiCycleDeterminism);
    RUN_TEST(InvalidTransitionsAndUnknownMachine);
    RUN_TEST(ClockConverterRoundTrip);
    RUN_TEST(SchedulerDeterminism);
    RUN_TEST(AddressSpaceBehavior);
    RUN_TEST(DeviceManagerOwnership);
    RUN_TEST(MixerPanLaw);
    RUN_TEST(MixerMute);
    RUN_TEST(MixerLinearSummation);
    RUN_TEST(TestMachineToMixerIntegration);
    RUN_TEST(MixerPipelineDeterminism);
    RUN_TEST(EndpointResamplerBehavior);
    RUN_TEST(EndpointSampleFormatClassifiesAndConverts);
    RUN_TEST(NullAudioOutputBehavior);
    RUN_TEST(PlaybackStateMachine);
    RUN_TEST(SendCommandAbi);
    RUN_TEST(PlaybackNullArgumentSafety);
    RUN_TEST(PlaybackStopStartCyclesAreClean);
    RUN_TEST(BoundedFrameQueueBehavior);
    RUN_TEST(WasapiSharedOutputBehavior);
    RUN_TEST(WasapiOutputAbi);
    RUN_TEST(AudioOutputDiagnosticsNullArgumentSafety);
    RUN_TEST(OutputRateSelectionAbi);
    RUN_TEST(MachineRegistryBehavior);
    RUN_TEST(MachineRegistryAbi);
    RUN_TEST(ChannelMeterInfoAndSettersRoundTrip);
    RUN_TEST(AllResetReturnsAChannelToItsDefaultPan);
    RUN_TEST(SendCommandClearsChannelLevelReadings);
    RUN_TEST(DcBlockRemovesAConstantOffsetOnlyWhenItIsOn);
    RUN_TEST(LeadTrimDropsOnlyTheSilenceBeforeTheFirstSound);
    RUN_TEST(ChannelMeterAndMasterAffectMixedOutput);

    RUN_TEST(ResourceResolverLooseFileResolved);
    RUN_TEST(ResourceResolverMissing);
    RUN_TEST(ResourceResolverAmbiguous);
    RUN_TEST(ResourceResolverHashMismatch);
    RUN_TEST(ResourceResolverUnspecifiedHashNotRequired);
    RUN_TEST(ResourceResolverCorrectHashAccepted);
    RUN_TEST(ResourceResolverZipEntryResolved);
    RUN_TEST(ResourceResolverLooseAndZipBothCandidates);
    RUN_TEST(ResourceResolverSizeFilterNarrowsCandidates);
    RUN_TEST(ResourceResolverOptionalResourceMissingDoesNotBlock);
    RUN_TEST(ResourceResolverRejectsOversizedZipEntry);
    RUN_TEST(ResourceResolverDeterministicAcrossRepeatedResolves);
    RUN_TEST(ZipIndexRejectsPathTraversal);
    RUN_TEST(ZipIndexRejectsUnsupportedCompressionMethod);
    RUN_TEST(ZipIndexEnforcesUncompressedSizeCap);

    RUN_TEST(ResourceResolverArchiveScopeDisambiguatesZips);
    RUN_TEST(ResourceResolverArchiveScopeDisambiguatesFolders);
    RUN_TEST(ResourceResolverArchiveScopeExcludesOtherArchives);
    RUN_TEST(ResourceResolverArchiveScopeWorksWithoutHash);
    RUN_TEST(ResourceResolverNoArchiveRemainsAmbiguousAcrossArchives);
    RUN_TEST(ResourceResolverArchiveScopeDeterministicAcrossRepeatedResolves);
    RUN_TEST(ResourceResolverArchiveScopeSameNameAtDifferentPathsIsAmbiguousWithPathDetail);
    RUN_TEST(RomCrcSearchFindsRenamedZipEntry);
    RUN_TEST(RomCrcSearchIsOnlyUsedWhenNoNameMatches);
    RUN_TEST(RomCrcSearchAcceptsAlternativeCrcValues);
    RUN_TEST(RomCrcSearchFallsBackToEntrySize);
    RUN_TEST(RomCrcSearchRefusesSeveralMatches);
    RUN_TEST(RomCrcSearchReportsMismatches);
    RUN_TEST(RomCrcSearchDefinitionAttributesReachTheResolver);
    RUN_TEST(RomCrcSearchRepositoryDefinitionsAreOptedIn);
    RUN_TEST(RomCrcSearchFindsRenamedRealRoms);

    RUN_TEST(ParseGameDefinitionValidXml);
    RUN_TEST(ParseGameDefinitionMissingGameAttribute);
    RUN_TEST(ParseGameDefinitionMissingRomAttribute);
    RUN_TEST(ParseGameDefinitionMissingTrackAttribute);
    RUN_TEST(ParseGameDefinitionMissingTrackIdAttribute);
    RUN_TEST(ParseGameDefinitionManufacturerIsOptional);
    RUN_TEST(ParseGameDefinitionOptionalRomAttributesAreOptional);
    RUN_TEST(ParseGameDefinitionCrc32IsParsedAsHex);
    RUN_TEST(ParseGameDefinitionNoGameElement);
    RUN_TEST(ParseGameDefinitionRejectsOldRootElement);
    RUN_TEST(ParseGameDefinitionMalformedXml);
    RUN_TEST(ParseGameDefinitionRejectsDoctype);
    RUN_TEST(ParseGameDefinitionRejectsOversizedInput);
    RUN_TEST(ParseGameDefinitionDeterministicAcrossRepeatedParses);
    RUN_TEST(GameDefinitionBuildsRequiredResourcesForResolver);
    RUN_TEST(ParseGameDefinitionArchiveIsOptional);
    RUN_TEST(ParseGameDefinitionArchiveIsParsedWhenPresent);
    RUN_TEST(GameDefinitionBuildsRequiredResourcesWithArchiveScope);
    RUN_TEST(ParseGameDefinitionTrackTypeIsOptional);
    RUN_TEST(ParseGameDefinitionTrackTypeControlWhenPresent);
    RUN_TEST(ParseGameDefinitionTrackTypeWsgWhenPresent);
    RUN_TEST(ParseGameDefinitionTrackTypeUnknownValueIsRejected);
    RUN_TEST(ParseGameDefinitionTrackLoopsIsOptional);
    RUN_TEST(ParseGameDefinitionTrackLoopsFalseWhenPresent);

    RUN_TEST(Z80BasicLoadAndCycleCounting);
    RUN_TEST(Z80IncDecBoundaryFlags);
    RUN_TEST(Z80DjnzDoesNotAffectFlags);
    RUN_TEST(Z80AddCarryOverflowFlags);
    RUN_TEST(Z80AddHl16BitFlags);
    RUN_TEST(Z80SbcAdcHl16BitZeroFlag);
    RUN_TEST(Z80JumpSkipsInterveningCode);
    RUN_TEST(Z80CallAndReturnRoundTrip);
    RUN_TEST(Z80PushPopAfRoundTripsFlags);
    RUN_TEST(Z80LdAiAndLdArReadTheCorrectRegister);
    RUN_TEST(Z80CbBitSetResOnMemory);
    RUN_TEST(Z80IndexedIxLoadAndStore);
    RUN_TEST(Z80IndexedLoadStoreKeepsRealHlOperand);
    RUN_TEST(Z80NmiServicedCorrectly);
    RUN_TEST(Z80MaskableInterruptImOneWithEiDelay);
    RUN_TEST(Z80MaskableInterruptImTwoVectorTable);
    RUN_TEST(Z80MaskableInterruptImZeroCall);
    RUN_TEST(Z80MaskableInterruptImZeroJp);
    RUN_TEST(Z80MaskableInterruptImZeroRst);
    RUN_TEST(Z80MaskableInterruptImZeroEi);
    RUN_TEST(Z80MaskableInterruptImZeroUnhandledByteDoesNothing);
    RUN_TEST(Z80HaltWakesOnInterrupt);
    RUN_TEST(Z80AddressSpaceIntegration);
    RUN_TEST(Z80ExecuteIsDeterministic);

    RUN_TEST(I8039BasicMovAndCycleCounting);
    RUN_TEST(I8039AddCarryAuxCarryFlags);
    RUN_TEST(I8039JumpWithinPage);
    RUN_TEST(I8039DjnzLoop);
    RUN_TEST(I8039CallAndReturnRoundTrip);
    RUN_TEST(I8039Port1OutputAndReadback);
    RUN_TEST(I8039ExternalBusMovx);
    RUN_TEST(I8039TimerOverflowServicesInterrupt);
    RUN_TEST(I8039ExternalIrqServicedAndRetrRestoresPsw);
    RUN_TEST(I8039MemoryBankSelectAffectsJump);
    RUN_TEST(H6280ResetState);
    RUN_TEST(H6280LoadImmediateFlagsAndCycles);
    RUN_TEST(H6280MemoryMapperTamTma);
    RUN_TEST(H6280ZeroPageAndStackUseMapperRegister1);
    RUN_TEST(H6280AddressingModesLoadFromMappedRam);
    RUN_TEST(H6280BlockTransferTiiCyclesAndData);
    RUN_TEST(H6280BlockTransferTinTddTiaTai);
    RUN_TEST(H6280BranchesAndBitBranches);
    RUN_TEST(H6280DecimalAndBinaryArithmeticFlags);
    RUN_TEST(H6280TransferFlagAndRegisterSwaps);
    RUN_TEST(H6280BitOpsTstTsbTrbRmbSmb);
    RUN_TEST(H6280StackSubroutinesAndTransfers);
    RUN_TEST(H6280InternalIoPageIsNotForwarded);
    RUN_TEST(H6280InterruptsVectorsMaskPriorityAndRti);
    RUN_TEST(H6280TimerFiresTiqAndScaleDoublesPeriod);
    RUN_TEST(H6280SpeedModeCshCsl);
    RUN_TEST(H6280CyclesConsumedThisCallAdvancesInsideExecute);
    RUN_TEST(H6280DeterministicAcrossRuns);
    RUN_TEST(M6809ResetState);
    RUN_TEST(M6809ImmediateLoadFlagsAndCycles);
    RUN_TEST(M6809AddSubFlagsOverflowAndCarry);
    RUN_TEST(M6809DirectAndExtendedAddressing);
    RUN_TEST(M6809IndexedAddressingVariants);
    RUN_TEST(M6809ShiftAndRotateOps);
    RUN_TEST(M6809IncDecNegComClr);
    RUN_TEST(M6809SixteenBitLoadStoreAndArithmetic);
    RUN_TEST(M6809BranchesShortAndLong);
    RUN_TEST(M6809JsrBsrRts);
    RUN_TEST(M6809PushPullMultipleRegisters);
    RUN_TEST(M6809LeaSetsFlagsAndLdsTracking);
    RUN_TEST(M6809TfrAndExg);
    RUN_TEST(M6809SwiAndRtiRoundTrip);
    RUN_TEST(M6809NmiMaskedUntilFirstStackWrite);
    RUN_TEST(M6809FirqPushesPartialState);
    RUN_TEST(M6809IrqMaskingAndPriorityOverFirq);
    RUN_TEST(M6809DaaAfterBcdAddition);
    RUN_TEST(M6809MulOperation);
    RUN_TEST(M6809SexSignExtends);
    RUN_TEST(M6809SyncWaitsForPendingInterrupt);
    RUN_TEST(M6809CwaiPushesStateAndWaits);
    RUN_TEST(M6809CyclesConsumedThisCallAdvancesInsideExecute);
    RUN_TEST(M6809DeterministicAcrossRuns);
    RUN_TEST(Rp2a03ResetState);
    RUN_TEST(Rp2a03ResetBusSequence);
    RUN_TEST(Rp2a03LoadStoreFlagsAndCycles);
    RUN_TEST(Rp2a03OfficialOpcodeCycleCounts);
    RUN_TEST(Rp2a03UndocumentedOpcodeCycleCounts);
    RUN_TEST(Rp2a03PageCrossPenaltyAndDummyReads);
    RUN_TEST(Rp2a03AdcSbcExhaustiveBinary);
    RUN_TEST(Rp2a03DecimalFlagIsIgnored);
    RUN_TEST(Rp2a03LogicCompareBitExhaustive);
    RUN_TEST(Rp2a03ShiftRotateIncDec);
    RUN_TEST(Rp2a03AddressingWraparound);
    RUN_TEST(Rp2a03BranchesTakenAndPageCross);
    RUN_TEST(Rp2a03StackAndSubroutines);
    RUN_TEST(Rp2a03BrkAndRti);
    RUN_TEST(Rp2a03IrqTakenMaskedAndLevelTriggered);
    RUN_TEST(Rp2a03NmiEdgeAndPriority);
    RUN_TEST(Rp2a03NmiIgnoredBeforeFirstCycle);
    RUN_TEST(Rp2a03NmiDuringBrkTakesNmiVector);
    RUN_TEST(Rp2a03SetOverflowPin);
    RUN_TEST(Sh2ResetReadsTheVectors);
    RUN_TEST(Sh2ArithmeticFlagsAgainstAReferenceModel);
    RUN_TEST(Sh2ShiftsRotatesAndSwaps);
    RUN_TEST(Sh2MultiplyAndMultiplyAccumulate);
    RUN_TEST(Sh2Div1UnsignedDivision);
    RUN_TEST(Sh2DelayedBranchesAndSubroutines);
    RUN_TEST(Sh2MemoryAccessForms);
    RUN_TEST(Sh2ExceptionsInterruptsAndReturn);
    RUN_TEST(Sh2CycleCountsPerInstruction);
    RUN_TEST(Sh7604RegistersAreReadBackAtAnyWidth);
    RUN_TEST(Sh7604DivideUnit);
    RUN_TEST(Sh7604FreeRunningTimerAndItsInterrupts);
    RUN_TEST(Sh7604WatchdogAndBusController);
    RUN_TEST(Sh7604DmaController);
    RUN_TEST(Sega32xPwmFifoStatusAndRegisters);
    RUN_TEST(Sega32xPwmSamplePeriodLevelAndRouting);
    RUN_TEST(Sega32xPwmInterruptIntervalAndRunningConditions);
    RUN_TEST(Sega32xPwmRasterizesTheChangesToAnOutputRate);
    RUN_TEST(Sega32xSystemBootsFromTheCartridgeHeader);
    RUN_TEST(Sega32xSystemCommunicationRegisters);
    RUN_TEST(Sega32xSystemPwmInterruptServiceFeedsTheFifo);
    RUN_TEST(Sega32xSystemVerticalInterruptMaskAndClear);
    RUN_TEST(Sega32xPwmOutputFilterIsTheBoardsInputNetwork);
    RUN_TEST(Sega32xPwmMixerFiltersAreTheBoardsCircuit);
    RUN_TEST(Sega32xPwmDriverConfigIsParsedAndChecked);
    RUN_TEST(Sega32xPwmMachinePlaysTheGamesSamples);
    RUN_TEST(Sega32xPwmMachineRunsFasterThanRealTime);
    RUN_TEST(Sega32xMusicMachinePlaysBothUnits);
    RUN_TEST(Sega32xMusicMachinePlaysTheStartJinglesOfTheMaster);
    RUN_TEST(Sega32xZ80MachineSendsTheEventsOfTheOriginal);
    RUN_TEST(Sega32xMusicMachineHandsTheDriversSamplesToThePwmUnit);
    RUN_TEST(Sega32xMusicMachineTellsTheSlaveTheZ80DriversRequests);
    RUN_TEST(Sega32xZ80DriverTempoMatchesTheOriginal);
    RUN_TEST(Sega32xStarWarsArcadeMatchesTheOriginal);
    RUN_TEST(Sega32xStarWarsArcadePwmMatchesTheOriginal);
    RUN_TEST(Sega32xSpaceHarrierLogoMatchesTheOriginal);
    RUN_TEST(Sega32xAfterBurnerLogoMatchesTheOriginal);
    RUN_TEST(Sega32xZ80GamePlaysItsSongs);
    RUN_TEST(Sega32xMusicMachineMatchesTheGamesSongWrites);
    RUN_TEST(Rp2a03UndocumentedReadModifyWriteOpcodes);
    RUN_TEST(Rp2a03UndocumentedLoadStoreAndImmediateOpcodes);
    RUN_TEST(Rp2a03UndocumentedHighByteStoreOpcodes);
    RUN_TEST(Rp2a03KilJamsTheCpu);
    RUN_TEST(Rp2a03CyclesConsumedThisCallAdvancesInsideExecute);
    RUN_TEST(Rp2a03OpcodeObserverSeesEveryInstruction);
    RUN_TEST(Rp2a03DeterministicAcrossRuns);
    RUN_TEST(NesApuResetState);
    RUN_TEST(NesApuPulseFrequencyAndDutyCycles);
    RUN_TEST(NesApuPulseEnvelopeDecayAndLoop);
    RUN_TEST(NesApuPulseLengthCounterAndHalt);
    RUN_TEST(NesApuPulseSweep);
    RUN_TEST(NesApuTriangleWaveformAndLinearCounter);
    RUN_TEST(NesApuNoiseSequences);
    RUN_TEST(NesApuStatusRegisterAndChannelEnable);
    RUN_TEST(NesApuFrameCounterAndIrq);
    RUN_TEST(NesApuDmcReadsBytesAndRaisesIrq);
    RUN_TEST(NesApuDmcShiftsBitsLeastSignificantBitFirst);
    RUN_TEST(NesApuMixerMatchesTheNonLinearTables);
    RUN_TEST(NesApuPartialSamplesCarryOver);
    RUN_TEST(NesApuDeterministicAcrossRuns);
    RUN_TEST(Rp2c33ResetState);
    RUN_TEST(Rp2c33SoundIoEnableGatesTheRegisters);
    RUN_TEST(Rp2c33WavetableWriteNeedsTheWriteEnable);
    RUN_TEST(Rp2c33WavePlaybackAndFrequency);
    RUN_TEST(Rp2c33WaveHaltFreezesTheAddress);
    RUN_TEST(Rp2c33VolumeEnvelope);
    RUN_TEST(Rp2c33EnvelopeSpeedRegisterAndHalt);
    RUN_TEST(Rp2c33ModulatorTableAndPosition);
    RUN_TEST(Rp2c33ModulatorBendsThePitch);
    RUN_TEST(Rp2c33MasterVolumeAndGainClamp);
    RUN_TEST(Rp2c33ReadbackRegisters);
    RUN_TEST(Rp2c33RenderIsChunkIndependentAndDeterministic);
    RUN_TEST(Vrc6ResetState);
    RUN_TEST(Vrc6PulsePeriodAndDuty);
    RUN_TEST(Vrc6PulseConstantVolumeMode);
    RUN_TEST(Vrc6SawtoothAccumulation);
    RUN_TEST(Vrc6FrequencyControl);
    RUN_TEST(Vrc6EnableResetsThePhase);
    RUN_TEST(Vrc6BusAddressesReachTheRegisters);
    RUN_TEST(Vrc6MuteZeroesOnlyTheOutput);
    RUN_TEST(Vrc6RenderIsChunkIndependentAndDeterministic);
    RUN_TEST(Namco163RamAddressAndAutoIncrement);
    RUN_TEST(Namco163TimeDivisionFollowsTheChannelCount);
    RUN_TEST(Namco163ReadsTheWaveformAndKeepsThePhase);
    RUN_TEST(Namco163VolumeScalesTheSample);
    RUN_TEST(Namco163ChannelStreamsAddUpToTheChipOutput);
    RUN_TEST(Namco163MuteSilencesOnlyThatChannel);
    RUN_TEST(Namco163DisabledChipIsSilentAndStopped);
    RUN_TEST(Namco163SampleCountFollowsTheOriginalsTiming);
    RUN_TEST(Namco163RenderIsChunkIndependentAndDeterministic);
    RUN_TEST(Namco163ReplayMatchesTheRecordedStreams);
    RUN_TEST(Sunsoft5bRegistersAndAddressLatch);
    RUN_TEST(Sunsoft5bToneAndNoiseTiming);
    RUN_TEST(Sunsoft5bEnvelopeSteps);
    RUN_TEST(Sunsoft5bMixTable);
    RUN_TEST(Sunsoft5bChannelsAddUpAndMuteTakesAChannelOut);
    RUN_TEST(Sunsoft5bSampleCountChunksAndDeterminism);
    RUN_TEST(Sunsoft5bReplayMatchesTheRecordedStreams);
    RUN_TEST(Ym2612RegistersTimersAndDac);
    RUN_TEST(Ym2612ChannelsAddUpToTheChipOutput);
    RUN_TEST(Ym2612ChunkingAndDeterminism);
    RUN_TEST(Ym2612ReplayMatchesTheRecordedStreams);
    RUN_TEST(Sn76489TonesVolumesAndNoise);
    RUN_TEST(Sn76489ChunkingAndDeterminism);
    RUN_TEST(Sn76489ReplayMatchesTheRecordedStreams);
    RunMegaDriveTests();
    RUN_TEST(Vrc7InstrumentTableIsRequired);
    RUN_TEST(Vrc7RenderCountsSamplesAndCarriesTheRemainder);
    RUN_TEST(Vrc7UserInstrumentSoundsOnlyOnItsChannel);
    RUN_TEST(Vrc7BuiltInInstrumentReadsTheTable);
    RUN_TEST(Vrc7ChannelsAddUpToTheChipOutput);
    RUN_TEST(Vrc7MuteZeroesOnlyThatChannel);
    RUN_TEST(Vrc7ChannelsSevenToNineAndRhythmAreIgnored);
    RUN_TEST(Vrc7RenderIsChunkIndependentAndDeterministic);
    RUN_TEST(Vrc7ReplayMatchesTheRecordedStream);
    RUN_TEST(FdsDiskReadsFilesWithAndWithoutHeader);
    RUN_TEST(FdsDiskRejectsBrokenImages);
    RUN_TEST(FdsMachineInputsAreCheckedByNameAndCrc);
    RUN_TEST(FdsMachineLoadsFilesAndHandlesRequests);
    RUN_TEST(FdsMachineSetsOverlayInOrderAndSwitchingResets);
    RUN_TEST(FdsMachineHeaderDoesNotChangeTheSound);
    RUN_TEST(FdsMachineCountsBiosAndDiskAccesses);
    RUN_TEST(FdsMachineSoundChannelsAndMute);
    RUN_TEST(FdsMachineViaDefinitionXmlRealDisk);
    RUN_TEST(NesMachineRegisteredInDefaultCatalog);
    RUN_TEST(NesMachineExposesFiveLogicalChannels);
    RUN_TEST(NesMachineStartupClearsRamAndRunsInitRoutinesInOrder);
    RUN_TEST(NesMachineFrameRoutinesRunOncePerFrameInOrder);
    RUN_TEST(NesMachineSendCommandWritesTheDriverVariables);
    RUN_TEST(NesMachineAcceptsOnlyTheKindsItCanPlay);
    RUN_TEST(NesMachineSoundRoutinesTouchPpuAndInputStandIns);
    RUN_TEST(NesMachineSwitchIsIdenticalToAFreshStart);
    RUN_TEST(NesMachineMuteRecomputesTheMixer);
    RUN_TEST(NesMachineIsDeterministicAcrossInstances);
    RUN_TEST(NesMachineRejectsBadCartridgesAndDriverSettings);
    RUN_TEST(NesDriverConfigParsesAndRejects);
    RUN_TEST(NesMachineViaDefinitionXmlRealRomPlaysAllSongs);
    RUN_TEST(Mmc3PrgMapsBanksLikeTheOriginal);
    RUN_TEST(NesMmc3CartridgeAndDriverSettings);
    RUN_TEST(NesMachineMmc3BankingWramAndDmcReads);
    RUN_TEST(Smb3ViaDefinitionXmlRealRomMatchesTheRealGame);
    RUN_TEST(Vrc6PrgMapsBanksLikeTheOriginal);
    RUN_TEST(Vrc6PrgMapper26SwapsTheAddressLines);
    RUN_TEST(NesVrc6CartridgeAndDriverSettings);
    RUN_TEST(NesMachineVrc6BankingRequestCallAndSound);
    RUN_TEST(AkumajouViaDefinitionXmlRealRomMatchesTheRealGame);
    RUN_TEST(AkumajouVoicesDecodeLikeTheRomAndMatchTheNsf);
    RUN_TEST(AkumajouDmcReadsDependOnTheBankOnlyForTheVoices);
    RUN_TEST(Vrc7PrgMapsBanksAndDecodesTheWiring);
    RUN_TEST(NesVrc7CartridgeAndDriverSettings);
    RUN_TEST(GameDefinitionRomArchiveResolvesFromTwoArchives);
    RUN_TEST(NesVrc7MachineInputsAreChecked);
    RUN_TEST(NesMachineVrc7BankingWramFrameCounterAndSound);
    RUN_TEST(LagrangeViaDefinitionXmlRealRomMatchesTheRealGame);
    RUN_TEST(Namco163PrgMapsBanksAndDecodesTheSoundRegisters);
    RUN_TEST(NesNamco163CartridgeAndDriverSettings);
    RUN_TEST(NesNamco163MachineInputsAreChecked);
    RUN_TEST(NesMachineNamco163BankingSoundPortAndChannels);
    RUN_TEST(Fme7PrgMapsBanksAndRoutesTheSoundRegisters);
    RUN_TEST(NesFme7CartridgeAndDriverSettings);
    RUN_TEST(NesMachineFme7BankingSoundAndChannels);
    RUN_TEST(NesMachineControlTracksMakeNoRequestAndZeroIsARequest);
    RUN_TEST(GimmickViaDefinitionXmlRealRomMatchesTheRealGame);
    RUN_TEST(NesRequestRegisterSettingsParseAndReject);
    RUN_TEST(NesFrameCodeIsUnchangedWithoutTheNewSettings);
    RUN_TEST(NesMachinePassesTheRequestInTheChosenRegister);
    RUN_TEST(SilverSurferViaDefinitionXmlRealRomMatchesTheRealGame);
    RUN_TEST(RollingThunderViaDefinitionXmlRealRomMatchesTheRealGame);

    RUN_TEST(Hd63701ResetState);
    RUN_TEST(Hd63701ImmediateLoadFlagsAndCycles);
    RUN_TEST(Hd63701AddSubAdcSbcFlags);
    RUN_TEST(Hd63701DirectIndexedExtendedAddressing);
    RUN_TEST(Hd63701ShiftAndRotateOps);
    RUN_TEST(Hd63701IncDecNegComClrAccumulatorAndMemory);
    RUN_TEST(Hd63701SixteenBitLoadStoreAndArithmetic);
    RUN_TEST(Hd63701ConditionalBranches);
    RUN_TEST(Hd63701JsrBsrRts);
    RUN_TEST(Hd63701PushPullStack);
    RUN_TEST(Hd63701SwiAndRtiRoundTrip);
    RUN_TEST(Hd63701NmiEdgeTriggeredAndPriorityOverIrq1);
    RUN_TEST(Hd63701Irq1MaskedByCcI);
    RUN_TEST(Hd63701WaiPushesStateAndWaitsForInterrupt);
    RUN_TEST(Hd63701SlpWaitsWithoutPrePush);
    RUN_TEST(Hd63701TapDelaysInterruptRecognitionByOneInstruction);
    RUN_TEST(Hd63701CliDelaysInterruptRecognitionByOneInstruction);
    RUN_TEST(Hd63701DaaAfterBcdAddition);
    RUN_TEST(Hd63701MulOperation);
    RUN_TEST(Hd63701TrapOnIllegalOpcode);
    RUN_TEST(Hd63701AimOimEimTimBitManipulation);
    RUN_TEST(Hd63701XgdxAndUndocumentedOpcodes);
    RUN_TEST(Hd63701PortGpioReadWrite);
    RUN_TEST(Hd63701TimerGeneratesIrq2OnOutputCompare);
    RUN_TEST(Hd63701CyclesConsumedThisCallAdvancesInsideExecute);
    RUN_TEST(Hd63701DeterministicAcrossRuns);
    RUN_TEST(Okim6295ResetAndIdleStatus);
    RUN_TEST(Okim6295Pin7LowUsesDivisor165);
    RUN_TEST(Okim6295StartAndStopVoice);
    RUN_TEST(Okim6295InvalidStartStopIsIgnored);
    RUN_TEST(Okim6295AlreadyPlayingVoiceIgnoresNewStart);
    RUN_TEST(Okim6295RenderProducesOneSamplePerDivisorClocks);
    RUN_TEST(Okim6295VoicePlaysExactSampleCountThenStops);
    RUN_TEST(Okim6295MultipleVoicesIndependent);
    RUN_TEST(Okim6295VolumeAttenuationReducesAmplitude);
    RUN_TEST(Okim6295ResetDoesNotClearPendingPhraseHalf);
    RUN_TEST(Okim6295DeterministicAcrossInstances);

    RUN_TEST(GyrussMachineRegisteredInDefaultCatalog);
    RUN_TEST(GyrussMachineExposes16LogicalChannels);
    RUN_TEST(GyrussMachineBootSequenceReadsAndWrites);
    RUN_TEST(GyrussMachineCommandInjectionWritesAy1Registers);
    RUN_TEST(GyrussMachineCommandDispatchTriggersI8039Dac);
    RUN_TEST(GyrussMachineOnPanOverrideClearedResyncsPan);
    RUN_TEST(GyrussAyRcFilterCutoffsMatchComponentValues);
    RUN_TEST(GyrussAyRcFilterBypassDcAndReset);
    RUN_TEST(GyrussMachineAyFilterFollowsPortB);
    RUN_TEST(GyrussMixerLowPassMatchesMixerDescription);
    RUN_TEST(GyrussMixerLowPassResetClearsState);
    RUN_TEST(GyrussDefinitionXmlIsValid);
    RUN_TEST(GyrussViaDefinitionXmlRealRomBringUp);
    RUN_TEST(GyrussChannelMeterAbiDuringRealPlaybackReportsPerChannelPeak);

    RUN_TEST(VaporTrailMachineRegisteredInDefaultCatalog);
    RUN_TEST(VaporTrailMachineExposes22LogicalChannels);
    RUN_TEST(VaporTrailMachineBootHandshakeLeavesNoSongActive);
    RUN_TEST(VaporTrailMachineSendCommandAssertsIrq1AndLatchesByte);
    RUN_TEST(VaporTrailMachineReadingLatchClearsIrq1);
    RUN_TEST(VaporTrailMachineYm2151IrqReachesH6280Irq2);
    RUN_TEST(VaporTrailMachineDevicesReachableViaMemoryMap);
    RUN_TEST(VaporTrailMachineRenderIsDeterministicAcrossInstances);
    RUN_TEST(VaporTrailMachineSendCommandGatesSongSwitchWithStop);
    RUN_TEST(VaporTrailMachineSoundDeviceSyncTracksCumulativeCyclesAcrossBusAccesses);

    RUN_TEST(Cus30WaveRamIsPlainReadWrite);
    RUN_TEST(Cus30VoiceRegisterDecodeSetsFrequencyVolumeWaveformSelect);
    RUN_TEST(Cus30Register04SetsNextVoiceNoiseSw);
    RUN_TEST(Cus30Register04WrapsFromVoice7ToVoice0);
    RUN_TEST(Cus30SharedRamIsPlainReadWrite);
    RUN_TEST(Cus30Register5ReturnsLiveCounterPosition);
    RUN_TEST(Cus30RenderIsSilentWhenBothVolumesZero);
    RUN_TEST(Cus30RenderCounterFreezesWhileSilent);
    RUN_TEST(Cus30RenderProducesNonzeroSampleWhenActive);
    RUN_TEST(Cus30MonoWiringRunsAtTheInternalRateAndUsesOnlyTheLeftVolume);
    RUN_TEST(Cus30ResetClearsVoiceStateAndMemory);

    RUN_TEST(Dac8BitR2RSingleWriteHoldsForRestOfBlock);
    RUN_TEST(Dac8BitR2RMultipleWritesLandAtCorrectTickOffsets);
    RUN_TEST(Dac8BitR2RNoWriteHoldsPreviousBlocksFinalValue);
    RUN_TEST(Dac8BitR2RGainScalesOutputInFourSteps);
    RUN_TEST(Dac8BitR2RTwoInstancesAreIndependent);
    RUN_TEST(Dac8BitR2RReconstructIsDeterministic);

    RUN_TEST(SfMemoryMapMusicCpuRomRamAndDevices);
    RUN_TEST(SfMemoryMapSamplesCpuBankWindow);
    RUN_TEST(SfMemoryMapShortImagesAreZeroPadded);
    RUN_TEST(SfMemoryMapWithoutDevicesReadsZero);
    RUN_TEST(Model1MachineRegisteredInDefaultCatalog);
    RUN_TEST(Model1DriverConfigIsParsedAndChecked);
    RUN_TEST(MultiPcmAdapterPlaysAnEightBitSampleAndFollowsItsRegisters);
    RUN_TEST(MultiPcmAdapterPanTableFollowsTheChip);
    RUN_TEST(Model1MachineSerialPortDeliversTheBytesToTheProgram);
    RUN_TEST(Model1MachineMultiPcmWritesAndSampleBanksReachTheChips);
    RUN_TEST(Model1MachineSendsATrackAndRestartsForTheNextOne);
    RUN_TEST(Model1MachineYmChannelsCarryNoDirectCurrent);
    RUN_TEST(Model1MachineIdleVoiceAloneIsJudgedAsTheEndOfTheSong);
    RUN_TEST(Model1MachineVoiceBelowTotalLevel127KeepsTheSongGoing);
    RUN_TEST(LevelMatchingGainRaisesAndLowersTheMix);
    RUN_TEST(RoutingTimelineGainChangeLandsOnTheDelayedAudio);
    RUN_TEST(RoutingTimelinePanChangeSwitchesSidesAtTheSameFrame);
    RUN_TEST(RoutingTimelinePassedThroughChannelKeepsTimeWithTheConvertedOnes);
    RUN_TEST(RoutingTimelineUnmarkedChangeFollowsTheAudioDelay);
    RUN_TEST(RoutingTimelineInvertLeftNegatesTheLeftSideAtTheDelayedFrame);
    RUN_TEST(RoutingTimelineConstantRoutingMixesBitIdenticallyToTheDirectPath);
    RUN_TEST(RoutingTimelineUiPanOverrideIsReadLive);
    RUN_TEST(LevelMatchingLimiterKeepsTheMixBelowFullScale);
    RUN_TEST(LevelMatchingLimiterIsDeterministicAndLeavesQuietSignalsAlone);
    RUN_TEST(LevelMatchingRampSwitchesWithoutAStepAndEndsInBypass);
    RUN_TEST(LevelMatchingDoesNotChangeTheSongEndJudgement);
    RUN_TEST(LevelMatchingGameDefinitionAttributeAndAbiFunction);
    RUN_TEST(Model1ViaDefinitionXmlRealRomMatchesTheOriginal);
    RUN_TEST(Model2DaytonaViaDefinitionXmlRealRomMatchesTheOriginal);
    RUN_TEST(Model2ScspMachineIsRegisteredAndPlaysFromRealRoms);
    RUN_TEST(Model2ScspMachineBuildsTheMessageOfATrackAndItsSet);
    RUN_TEST(ScspWritesAfterTheDelayAddressTableAreIgnored);
    RUN_TEST(ScspDspDoesNotPassTheWrittenMemsWordOnInTheSameStep);
    RUN_TEST(Model2ScspViaDefinitionXmlRealRomMatchesTheOriginal);
    RUN_TEST(Model3MachineIsRegisteredAndBuildsTheMessageOfATrack);
    RUN_TEST(Model3MpegChannelsKeepTheirSides);
    RUN_TEST(Sega32xPwmChannelsKeepTheirSides);
    RUN_TEST(Model3ViaDefinitionXmlRealRomMatchesTheOriginal);
    RUN_TEST(Model3DigitalSoundBoardsStartTheirMusicSoonAfterTheRequest);
    RUN_TEST(SfMachineRegisteredInDefaultCatalog);
    RUN_TEST(Cps1MachineHandsEachCommandToTheSoundProgramForOneFrame);
    RUN_TEST(Cps1MachineBanksTheProgramAndRoutesTheChannels);
    RUN_TEST(Cps1MachineRealRomMatchesTheOriginal);
    RUN_TEST(Megasys1MachineHandsEachCommandToTheSoundProgramWithAnInterrupt);
    RUN_TEST(Megasys1MachineRoutesTheChannels);
    RUN_TEST(Megasys1MachineRealRomMatchesTheOriginal);
    RUN_TEST(Capcom2203MachineInterruptsTheSoundProgramFourTimesAFrame);
    RUN_TEST(Capcom2203MachineRoutesTheChannels);
    RUN_TEST(Capcom2203MachineRealRomMatchesTheOriginal);
    RUN_TEST(AyBoardsHandCommandsToTheSoundProgram);
    RUN_TEST(AyBoardsRealRomMatchesTheOriginal);
    RUN_TEST(BionicCommandoHandsOneCommandToAFrame);
    RUN_TEST(BionicCommandoRealRomMatchesTheOriginal);
    RUN_TEST(SfRomLayoutAssemblesTheSampleImage);
    RUN_TEST(SfSamplesCpuHasNoRam);
    RUN_TEST(SfSamplesCpuBankIsSelectedByIoPort);
    RUN_TEST(SfSamplesIrqRuns8000TimesPerSecondAsAHoldLine);
    RUN_TEST(SfMsmWritesFromTheSamplesCpuReachBothChips);
    RUN_TEST(SfCommandLatchAndNmiAt60Hz);
    RUN_TEST(SfSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(SfMusicStopIsAResetAndNothingIsSent);
    RUN_TEST(SfResetKeepsChannelMuteGainPan);
    RUN_TEST(SfAcceptsRawButNotWsgCommands);
    RUN_TEST(SfStereoRoutingFollowsTheYm2151OutputEnables);
    RUN_TEST(SfViaDefinitionXmlRealRomBringUp);
    RUN_TEST(SfRealRomSwitchAndStopMatchAFreshMachine);
    RUN_TEST(SfResamplingFeedCompensatesYm2151AndMsm5205GroupDelay);
    RUN_TEST(MameRouteGivesEachSpeakerTheMameWeight);
    RUN_TEST(NamcoBoardGainsFollowTheMameRouteValues);
    RUN_TEST(NamcoCus60MachinesAreRegistered);
    RUN_TEST(NamcoSystem86MachinesAreRegistered);
    RUN_TEST(NamcoSystem86RealRomEveryListedTrackSounds);
    RUN_TEST(NamcoSystem86RealRomSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(NamcoSystem86MatchesTheOriginalWrites);
    RUN_TEST(NamcoCus60RealRomSongsSoundAtOnce);
    RUN_TEST(NamcoCus60RealRomSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(NamcoCus60RealRomChannelsFollowTheLeftVolumeOnly);
    RUN_TEST(NamcoCus60RealRomRepeatedRequestKeepsTheSongLooping);
    RUN_TEST(NamcoCus60PacLandMatchesTheOriginalWrites);
    RUN_TEST(NamcoMappyMachinesAreRegistered);
    RUN_TEST(NamcoMappyRealRomRequestsSoundAtOnce);
    RUN_TEST(NamcoMappyRealRomSwitchingRequestsMatchesAFreshMachine);
    RUN_TEST(NamcoMappyToypopMatchesTheOriginalSoundTest);
    RUN_TEST(NamcoMappyLibbleRabbleMatchesTheOriginalSoundTest);
    RUN_TEST(NamcoMappyMappyMatchesTheOriginalSoundTest);
    RUN_TEST(NamcoMappyTowerOfDruagaMatchesTheOriginalSoundTest);
    RUN_TEST(NamcoMappyGrobdaMatchesTheOriginalSoundTest);
    RUN_TEST(NamcoMappyGaplusMatchesTheOriginalSoundTest);
    RUN_TEST(NamcoMusicStopSilencesTheBoardAndTheNextTunePlays);
    RUN_TEST(NamcoRequestHoldEndsARepeatingTune);
    RUN_TEST(NamcoPoleposMb88xxExecutesTheBasicInstructions);
    RUN_TEST(NamcoPoleposMb88xxTakesTheExternalInterruptOnTheRisingEdge);
    RUN_TEST(NamcoPoleposMachinesAreRegistered);
    RUN_TEST(NamcoPoleposRealRomRequestsSoundAtOnce);
    RUN_TEST(NamcoPoleposRealRomSwitchingRequestsMatchesAFreshMachine);
    RUN_TEST(NamcoPoleposRealRomMatchesTheOriginalWrites);
    RUN_TEST(NamcoPacmanMachinesAreRegistered);
    RUN_TEST(NamcoPacmanRealRomRequestsSoundAtOnce);
    RUN_TEST(NamcoPacmanRealRomSwitchingRequestsMatchesAFreshMachine);
    RUN_TEST(NamcoPacmanTunesMatchTheOriginalGame);
    RUN_TEST(NamcoSystem2MachineIsRegistered);
    RUN_TEST(NamcoSystem2RealRomEveryListedTrackSounds);
    RUN_TEST(NamcoSystem2RealRomEffectsSoundThroughTheC140);
    RUN_TEST(NamcoSystem2RealRomSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(NamcoSystem2MatchesTheOriginalWrites);
    RUN_TEST(NamcoSystem2BurningForceAndDragonSaberMatchTheOriginalWrites);
    RUN_TEST(NamcoSystem21SuzukaEffectsMatchTheOriginalWrites);
    RUN_TEST(NamcoSystem21SuzukaRaceMusicMatchesTheOriginalWrites);
    RUN_TEST(NewRallyXTune3DoesNotDependOnWhatSoundedBefore);
    RUN_TEST(NamcoGalagaMachineIsRegistered);
    RUN_TEST(NamcoGalagaDriverConfigIsChecked);
    RUN_TEST(NamcoGalagaRealRomRequestsSoundAtOnce);
    RUN_TEST(NamcoGalagaRealRomSwitchingRequestsMatchesAFreshMachine);
    RUN_TEST(NamcoGalagaDigDugMatchesTheOriginalWrites);
    RUN_TEST(NamcoGalagaXeviousMatchesTheOriginalWrites);
    RUN_TEST(NamcoGalagaXeviousRepeatedTuneMatchesTheOriginalWrites);
    RUN_TEST(NamcoGalagaDigDugWalkingTuneAndHurryUpMatchTheOriginalSoundTest);
    RUN_TEST(NamcoGalagaBosconianMatchesTheOriginalWrites);
    RUN_TEST(NamcoGalagaBosconianMatchesTheOriginalLevels);
    RUN_TEST(NamcoGalagaXeviousNoiseMatchesTheOriginalLevels);
    RUN_TEST(NamcoNb1MachineIsRegistered);
    RUN_TEST(NamcoNa1MachineIsRegistered);
    RUN_TEST(NamcoNa1RealRomListedSongsSound);
    RUN_TEST(NamcoNa1RealRomSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(NamcoNa1RealRomEveryChangeOfRequestSoundsAsOnAFreshMachine);
    RUN_TEST(NamcoNa1RealRomStopSilencesTheSong);
    RUN_TEST(NamcoNa1RealRomSongsKeepPlayingPastTenSeconds);
    RUN_TEST(NamcoNa1RealRomTheGameWritesNoRequestsWhileASongPlays);
    RUN_TEST(M37702IdleLoopSkippingMatchesStepping);
    RUN_TEST(NamcoNa1MatchesTheOriginalWrites);
    RUN_TEST(NamcoNb1RealRomEveryListedTrackSounds);
    RUN_TEST(NamcoNb1RealRomSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(NamcoNb1MatchesTheOriginalWrites);
    RUN_TEST(NamcoNb1KeepsTheOriginalsTempo);
    RUN_TEST(DragonSpiritMachineRegisteredInDefaultCatalog);
    RUN_TEST(NamcoTceptorMachineIsRegistered);
    RUN_TEST(NamcoTceptorRealRomEveryListedTrackSounds);
    RUN_TEST(NamcoTceptorRealRomSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(NamcoTceptorMatchesTheOriginalWrites);
    RUN_TEST(NamcoTceptorSecondPortMatchesTheOriginalDacWrites);
    RUN_TEST(NamcoTceptorDacIsIdleWhileASongPlays);
    RUN_TEST(NamcoTceptorNameEntrySongKeepsRunning);
    RUN_TEST(DragonSpiritMachineExposes18LogicalChannels);
    RUN_TEST(DragonSpiritMachineSendCommandWritesTriRam);
    RUN_TEST(DragonSpiritMachineSendCommandIsReentrantSafe);
    RUN_TEST(DragonSpiritMachineVblankIrqAssertsAndCanBeAcked);
    RUN_TEST(DragonSpiritMachineBankSwitchSelectsAmongEightBanks);
    RUN_TEST(DragonSpiritMachineDevicesReachableViaMemoryMap);
    RUN_TEST(DragonSpiritMachineRenderIsDeterministicAcrossInstances);
    RUN_TEST(DragonSpiritMachineMcuBootsAlongsideAudiocpu);
    RUN_TEST(DragonSpiritMachineTriRamIsSharedBetweenAudiocpuAndMcu);
    RUN_TEST(DragonSpiritMachineMcuVblankIrq1AssertsAndCanBeAcked);
    RUN_TEST(DragonSpiritMachineMcuBankSwitchSelectsAmongTwentyFourBanks);
    RUN_TEST(DragonSpiritMachineDac0Dac1ReceiveValuesViaMcuBusWrites);
    RUN_TEST(DragonSpiritAssembleSoundRomsThrowsWhenRequiredResourceMissing);
    RUN_TEST(DragonSpiritAssembleSoundRomsMirrorsVoice0AcrossChip0);
    RUN_TEST(DragonSpiritAssembleSoundRomsPlacesVoiceChipsAtCorrectOffsets);
    RUN_TEST(DragonSpiritViaDefinitionXmlRealRomBringUp);
    RUN_TEST(DragonSpiritFirstCommandAfterInitializeDoesNotReset);
    RUN_TEST(DragonSpiritLaterCommandsReset);
    RUN_TEST(DragonSpiritResetKeepsChannelMuteGainPan);
    RUN_TEST(DragonSpiritSwitchingSongsMatchesAFreshMachine);
    RUN_TEST(DragonSpiritWsgWritesTheRequestTableAndLeavesTriRamAlone);
    RUN_TEST(DragonSpiritAcceptsWsgOnlyUpToTheLastNumber);
    RUN_TEST(DragonSpiritWsgAfterACommandResetsFirst);
    RUN_TEST(DragonSpiritWsgRealRomPlaysEveryListedNumber);
    RUN_TEST(NamcoSystem1OtherGamesSoundEveryListedSong);
    RUN_TEST(NamcoSystem1MatchesTheOriginalWrites);

    RUN_TEST(VaporTrailDefinitionXmlIsValid);
    RUN_TEST(VaporTrailViaDefinitionXmlRealRomBringUp);

    RUN_TEST(BubbleSystemBiosVariantIsRegisteredAndNeedsOnlySoundResources);
    RUN_TEST(BubbleSystemBiosModeNeverRunsMainCpuAndPulsesSoundNmiPerFrame);
    RUN_TEST(BubbleSystemBiosModeIsDeterministic);
    RUN_TEST(BubbleSystemBiosModeDeliversPlayerCommandsToSoundZ80);
    RUN_TEST(BubbleSystemBiosModeSendCommandRestartsBoardFromPowerOn);
    RUN_TEST(BubbleSystemBiosModeStaleCommandDoesNotLeakIntoNextColdRestart);
    RUN_TEST(BubbleSystemPublishesOnlyTheBiosOnlyEntry);
    RUN_TEST(BubbleSystemBiosDefinitionXmlIsValid);
    RUN_TEST(BubbleSystemBiosViaDefinitionXmlRealRomBringUp);

    RUN_TEST(M68000ResetVectorLoadsInitialSpAndPc);
    RUN_TEST(M68000MoveqAndAddSetsFlagsCorrectly);
    RUN_TEST(M68000SubtractionSetsCarryAndOverflow);
    RUN_TEST(M68000BranchAndSubroutineCallRoundTrips);
    RUN_TEST(M68000DbccLoopCountsDownCorrectly);
    RUN_TEST(M68000AutovectorLevel7InterruptTakesExpectedFrame);
    RUN_TEST(M68000MaskedInterruptIsNotTakenUntilUnmasked);
    RUN_TEST(M68000MovemPredecrementAndPostincrementRoundTrip);
    RUN_TEST(M68000LineAAndLineFTakeTheirOwnVectors);
    RUN_TEST(M68000AbcdSbcdMemoryFormsUsePredecrementedBytes);
    RUN_TEST(M68000StandardTimingsMatchThePublishedTimes);
    RUN_TEST(M68000ShiftAndRotateMatchStandardSemantics);
    RUN_TEST(M68000ExecuteIsDeterministic);
    RUN_TEST(M68000MovepTransfersOddBytesOnly);
    RUN_TEST(M68000AbcdSbcdNbcdPerformDecimalCorrection);
    RUN_TEST(M68000AddqSubqWordToAddressRegisterUsesFull32Bits);

    RUN_TEST(XBoardMachineBootSequenceReadsAndWrites);
    RUN_TEST(XBoardMachineCommandInjectionTriggersNmi);
    RUN_TEST(XBoardMachineRepeatedCommandsReArmNmi);
    RUN_TEST(XBoardMachineRegisteredInDefaultCatalog);
    RUN_TEST(XBoardMachineClockCarryForwardBoundsLongRunDrift);
    RUN_TEST(XBoardMachineChannelPanAutoSyncsUnlessOverridden);

    RUN_TEST(OutRunMachineBootSequenceReadsAndWrites);
    RUN_TEST(OutRunMachineCommandInjectionTriggersNmi);
    RUN_TEST(OutRunMachineRepeatedCommandsReArmNmi);
    RUN_TEST(OutRunMachineRegisteredInDefaultCatalog);

    RUN_TEST(SegaPcmDiscreteRegistersAndPlayback);
    RUN_TEST(SpaceHarrierMachineRegisteredInDefaultCatalog);
    RUN_TEST(SpaceHarrierRomLayoutAssemblesTheImages);
    RUN_TEST(SpaceHarrierMachineSyntheticBusWiring);
    RUN_TEST(SpaceHarrierMachineSwitchRestartsFromPowerOn);
    RUN_TEST(SpaceHarrierViaDefinitionXmlRealRomBringUp);
    RUN_TEST(SpaceHarrierViaDefinitionXmlRealRomPlaysEverySong);
    RUN_TEST(SpaceHarrierReplayMatchesTheOriginalBoard);
    RUN_TEST(HangOnBoardRealRomWritesMatchTheOriginal);
    RUN_TEST(SegaPcmBoardRealRomWritesMatchTheOriginal);
    RUN_TEST(SegaPcmBoardRealRomTurboOutRunRequestsEachSongOnce);
    RUN_TEST(SegaPcmBoardRealRomGlocSongsMatchTheOriginal);
    RUN_TEST(XBoardRealRomSuperMonacoGpMatchesTheOriginal);
    RUN_TEST(SpaceHarrierSongSwitchThroughTheCAbiKeepsPlaying);
    RUN_TEST(EveryMachineKeepsPlayingThroughTheCAbiAfterSwitchesAndReset);
    RUN_TEST(SelectingATrackWhilePausedStartsTheNewSongFromAFreshPipeline);
    RUN_TEST(ManyGameSwitchesOverTheEndpointKeepTheOverflowAndTheResourcesFlat);
    RUN_TEST(PlaybackPumpStopsRenderingAfterThreeExceptionsInARow);
    RUN_TEST(PlaybackFaultIsReportedThroughTheCAbi);
    RUN_TEST(PlaybackPumpWithALeadRendersAheadOfRealTime);
    RUN_TEST(PlaybackPumpPauseWaitsForTheBlockInProgress);
    RUN_TEST(SfSongSwitchThroughTheCAbiKeepsPlaying);

    RUN_TEST(Ym2151RegisterAccessAndStatusBusy);
    RUN_TEST(Ym2151TimerAFiresAfterProgrammedPeriod);
    RUN_TEST(Ym2151TimerBFiresAfterProgrammedPeriod);
    RUN_TEST(Ym2151TimerIrqAssertsAndClears);
    RUN_TEST(Ym2151ChannelOutputReachesPerChannelBuffers);
    RUN_TEST(Ym2151RenderIsDeterministicAndLosesNoChipTime);
    RUN_TEST(XBoardMachineYm2151IrqAndCommandNmiDoNotConflict);

    RUN_TEST(Ym2203RegisterAccessAndStatusBusy);
    RUN_TEST(Ym2203TimerAFiresAfterProgrammedPeriod);
    RUN_TEST(Ym2203TimerBFiresAfterProgrammedPeriod);
    RUN_TEST(Ym2203ChannelOutputReachesPerChannelBuffers);
    RUN_TEST(Ym2203RenderIsDeterministicAndLosesNoChipTime);

    RUN_TEST(Msm5205RenderProducesOneSamplePerPeriodAndCarriesPartialClocks);
    RUN_TEST(Msm5205VckHandlerFiresBeforeThatSamplesDecode);
    RUN_TEST(Msm5205ResetPinForcesSilenceRegardlessOfData);
    RUN_TEST(Msm5205RepeatedStrongNibbleProducesGrowingNonSilentSignal);
    RUN_TEST(Msm5205SlaveDecodesOncePerWriteAtTheWriteTime);
    RUN_TEST(Msm5205SlaveResetBitAndDataNibble);
    RUN_TEST(Msm5205SlaveWriteTimingIsIndependentOfRenderChunking);

    RUN_TEST(DariusCommandInterfaceSlaveNmiGatedByEnableFlag);
    RUN_TEST(DariusCommandInterfaceSendDeliversByteViaTwoNibbles);
    RUN_TEST(DariusCommandInterfaceSlaveReadClearsStatusAndNmi);

    RUN_TEST(DariusMachineConstructsAndRegistersThirteenChannels);
    RUN_TEST(DariusMachineTwoZ80sCoordinateViaSharedAdpcmLatch);
    RUN_TEST(DariusMachineCommandInjectionDeliversViaPc060haToAudiocpuNmi);
    RUN_TEST(DariusMachineRepeatedCommandsReAssertNmi);
    RUN_TEST(DariusMachineFirstCommandAfterBootSendsNoStop);
    RUN_TEST(DariusMachineSwitchSendsStopThenTheCommand);
    RUN_TEST(DariusMachineResetForgetsTheActiveSong);
    RUN_TEST(DariusMachineRegisteredInDefaultCatalog);
    RUN_TEST(DariusMachineOnPanOverrideClearedResyncsPan);

    RUN_TEST(DariusDefinitionXmlIsValid);
    RUN_TEST(DariusViaDefinitionXmlRealRomBringUp);
    RUN_TEST(DariusAudiocpuPollingDiagnostic);
    RUN_TEST(DariusSongSwitchDoesNotMixSongs);
    RUN_TEST(DariusSwitchFromBgmToSeStopsTheBgm);
    RUN_TEST(DariusSongSwitchThroughUnrenderedStopDoesNotMixSongs);

    RUN_TEST(Ym2610RegisterAccessAndStatusBusy);
    RUN_TEST(Ym2610FmChannelOutputReachesPerChannelBuffers);
    RUN_TEST(Ym2610FmHighBankChannelsHonourPanRegister);
    RUN_TEST(Ym2610AdpcmAChannelPlaysSampleFromExternalRom);
    RUN_TEST(Ym2610AdpcmBChannelPlaysSampleFromExternalRom);
    RUN_TEST(Ym2610SsgChannelOutputReachesPerChannelBuffers);
    RUN_TEST(Ym2610RenderIsDeterministicAndLosesNoChipTime);

    RUN_TEST(NinjaWarriorsMachineConstructsAndRegistersFourteenChannels);
    RUN_TEST(NinjaWarriorsMachineCommandInjectionDeliversViaTc0140sytToAudiocpuNmi);
    RUN_TEST(NinjaWarriorsMachineRepeatedCommandsReAssertNmi);
    RUN_TEST(NinjaWarriorsMachineRegisteredInDefaultCatalog);
    RUN_TEST(NinjaWarriorsMachineFmAdpcmChannelsStayCenteredUnlessOverridden);
    RUN_TEST(NinjaWarriorsMachineRoutingCountsTheOutputBitsOfEachChannel);
    RUN_TEST(NinjaWarriorsMachineFollowsThePanControlPorts);
    RUN_TEST(NinjaWarriorsMachineTaitoF2MixSendsEachChipOutputToItsOwnSpeaker);
    RUN_TEST(NinjaWarriorsMachineTaitoF2MixRemovesTheSsgRestingDc);

    RUN_TEST(NinjaWarriorsDefinitionXmlIsValid);
    RUN_TEST(NinjaWarriorsViaDefinitionXmlRealRomBringUp);
    RUN_TEST(NinjaWarriorsNoStrayVoiceAfterBoot);
    RUN_TEST(NinjaWarriorsAudiocpuPollingDiagnostic);
    RUN_TEST(NinjaWarriorsYm2610RegisterTraceDiagnostic);
    RUN_TEST(NinjaWarriorsKeyOnSweepDiagnostic);

    RUN_TEST(MetalBlackMachineConstructsAndRegistersFourteenChannels);
    RUN_TEST(MetalBlackMachineCommandInjectionDeliversViaTc0140sytToAudiocpuNmi);
    RUN_TEST(MetalBlackMachineRegisteredInDefaultCatalog);

    RUN_TEST(MetalBlackDefinitionXmlIsValid);
    RUN_TEST(MetalBlackViaDefinitionXmlRealRomBringUp);
    RUN_TEST(MetalBlackSongSwitchDoesNotMixSongs);
    RUN_TEST(MetalBlackAudiocpuPollingDiagnostic);
    RUN_TEST(MetalBlackYm2610RegisterTraceDiagnostic);
    RUN_TEST(MetalBlackKeyOnSweepDiagnostic);
    RUN_TEST(TaitoYm2610RealRomWritesMatchTheOriginal);
    RUN_TEST(Z80Ym2610MachineHandsTheCommandToTheSoundProgramAndBanks);
    RUN_TEST(Z80Ym2610BootCommandsComeFromTheDriverElement);
    RUN_TEST(Z80Ym2610PsikyoPowerOnSampleDoesNotSoundAfterTheBoot);

    RUN_TEST(SegaPcmVoiceRegisterReadback);
    RUN_TEST(SegaPcmVoiceEnableAndBankSelect);
    RUN_TEST(SegaPcmLoopAndStopAtEndAddress);
    RUN_TEST(SegaPcmVoiceChannelOutputAndPan);
    RUN_TEST(SegaPcmRenderIsDeterministicAndLosesNoMasterClocks);
    RUN_TEST(XBoardMachineSegaPcmAudioReachesMixer);

    RUN_TEST(Ay8910RegisterSemanticsUpdateInternalState);
    RUN_TEST(Ay8910PortWriteCallbackFiresOnEnableEdge);
    RUN_TEST(Ay8910ToneGeneratorOutputMatchesProgrammedPeriod);
    RUN_TEST(Ay8910NoiseGeneratorAdvancesThePseudoRandomSequence);
    RUN_TEST(Ay8910EnvelopeGeneratorFollowsAKnownShape);
    RUN_TEST(Ay8910ChannelOutputReachesPerChannelBuffers);
    RUN_TEST(Ay8910LegacyNormalizedMixHasNoDcOffsetAndMatchesMameLevels);
    RUN_TEST(Ay8910RenderIsDeterministicAndLosesNoChipTime);

    RUN_TEST(GradiusMachineBootSequenceReadsAndWrites);
    RUN_TEST(GradiusMachineCommandInjectionTriggersIrq);
    RUN_TEST(GradiusMachineRepeatedCommandsReAssertIrq);
    RUN_TEST(GradiusMachineRegisteredInDefaultCatalog);
    RUN_TEST(GradiusMachineMainCpuSharedRamBridgeReachesSoundZ80);
    RUN_TEST(GradiusMachineMainCpuSharedRamBridgeDropsEvenByteWrite);
    RUN_TEST(GradiusMachineMainCpuSoundlatchAndOutlatchReachZ80Irq);

    RUN_TEST(K005289RegisterSemanticsUpdateInternalState);
    RUN_TEST(K005289WaveformGenerationMatchesProgrammedFrequencyAndProm);
    RUN_TEST(K005289ChannelOutputReachesPerVoiceBuffers);

    RUN_TEST(Vlm5030RegisterAndPinSemanticsUpdateInternalState);
    RUN_TEST(Vlm5030FrameParsingDecodesKnownBitPackedVoiceData);
    RUN_TEST(Vlm5030ChannelOutputReachesItsBuffer);
    RUN_TEST(Vlm5030FallingEnergyInterpolationStaysWithinTheFrameEnergies);

    RUN_TEST(SrcPreservesDcLevel);
    RUN_TEST(SrcPreservesSineAmplitude);
    RUN_TEST(SrcBlockBoundaryIsContinuous);
    RUN_TEST(SrcIsDeterministic);
    RUN_TEST(SrcHandlesNonIntegerRatioAndProducesRequestedCount);
    RUN_TEST(SrcAttenuatesImagesOnUpsample);
    RUN_TEST(SrcAntiAliasPreservesDcOnDownsample);
    RUN_TEST(SrcAntiAliasFrequencyResponse);
    RUN_TEST(SoxrSrcPreservesDcLevel);
    RUN_TEST(SoxrSrcAntiAliasFrequencyResponse);
    RUN_TEST(SoxrSrcIsDeterministic);
    RUN_TEST(SoxrSrcSteadyStateAcrossManySmallBlocksNeedsNoRepeatedPadding);
    RUN_TEST(ResamplingMixerFeedPassthroughAndResample);
    RUN_TEST(XBoardMachineYm2151ReachesMixerThroughResampler);
    RUN_TEST(ResamplingMixerFeedCompensatesGroupDelayAcrossDifferentNativeRates);
    RUN_TEST(ResamplingMixerFeedNeverRunsShortOfOutputAtTheBoardRates);
    RUN_TEST(AnalogFilterOffIsAnExactPassThrough);
    RUN_TEST(AnalogFilterModel1FrequencyResponseMatchesTheFirstOrderDesign);
    RUN_TEST(AnalogFilterModel2FrequencyResponseMatchesTheTwoStageDesign);
    RUN_TEST(AnalogFilterOnlyTouchesMarkedChannels);
    RUN_TEST(AnalogFilterModeChangeCrossfadesWithoutAStep);
    RUN_TEST(AnalogFilterAbiValidatesArguments);
    RUN_TEST(MegaDriveMachinesMarkTheirFmAndPsgChannelsForTheAnalogFilter);

    RUN_TEST(AfterBurner2DefinitionXmlIsValid);
    RUN_TEST(AfterBurner2ReferenceBringUp);
    RUN_TEST(ChannelMeterAbiDuringRealPlaybackReportsNonZeroPeak);
    RUN_TEST(OutRunDefinitionXmlIsValid);
    RUN_TEST(OutRunTrackSwitchReferenceBringUp);
    RUN_TEST(GradiusAy8910AndK005289RealRomBringUp);
    RUN_TEST(GradiusDefinitionXmlIsValid);
    RUN_TEST(GradiusViaDefinitionXmlRealRomBringUp);

    // The summary line is read by tools/verify.ps1 (the sum over all shards must equal a full run).
    std::printf("SUMMARY: pass=%d fail=%d\n", g_passes, g_failures);
    if (g_failures == 0) {
        std::printf("native lifecycle tests: all checks passed\n");
        return 0;
    }
    std::printf("native lifecycle tests: %d check(s) FAILED\n", g_failures);
    return 1;
}
