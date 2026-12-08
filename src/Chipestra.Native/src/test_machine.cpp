// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "test_machine.h"

#include <atomic>
#include <stdexcept>
#include <string>

namespace {
std::atomic<std::int64_t> g_failAfterBlocks{-1};
std::atomic<float> g_firstChannelPan{0.0f};
}  // namespace

TestMachine::TestMachine(std::size_t channelCount) {
    if (channelCount == 0) {
        channelCount = 1;
    }
    channels_.reserve(channelCount);
    for (std::size_t i = 0; i < channelCount; ++i) {
        channels_.push_back(LogicalChannel{static_cast<ChannelId>(i), "TEST_MACHINE", "Channel " + std::to_string(i)});
    }
    channels_[0].Pan = g_firstChannelPan.load();
    channels_[0].DefaultPan = channels_[0].Pan;
}

void TestMachine::SetFirstChannelPanForTest(float pan) {
    g_firstChannelPan.store(pan);
}

void TestMachine::SetRenderFailureAfterBlocksForTest(std::int64_t blocks) {
    g_failAfterBlocks.store(blocks);
}

void TestMachine::Initialize() {
    // No-op: deterministic, no ROM/audio device I/O. Channel registration
    // happens lazily on Render()'s first call instead, since Initialize()
    // has no sink to register with.
}

void TestMachine::Reset() {
    render_call_count_ = 0;
}

void TestMachine::Shutdown() {
    // No-op: nothing was acquired in Initialize.
}

std::vector<LogicalChannel>& TestMachine::LogicalChannels() {
    return channels_;
}

void TestMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    ++render_call_count_;
    const std::int64_t failAfter = g_failAfterBlocks.load();
    if (failAfter >= 0 && render_call_count_ > static_cast<std::uint64_t>(failAfter)) {
        throw std::runtime_error("synthetic render failure");
    }

    if (sink == nullptr) {
        return;
    }
    for (const LogicalChannel& channel : channels_) {
        if (!sink->HasChannel(channel.Id)) {
            sink->RegisterChannel(channel.Id);
        }
    }

    // Fixed, deterministic pattern (amplitude/shape are arbitrary; only
    // determinism matters here) - repeats every 4 samples.
    static constexpr float kPattern[4] = {0.5f, -0.5f, 0.25f, -0.25f};

    for (EmuTick i = 0; i < duration.ticks; ++i) {
        const float base = kPattern[i % 4];
        float sample = base;
        sink->WriteSamples(kChannelId, &sample, 1);
        for (std::size_t c = 1; c < channels_.size(); ++c) {
            sample = base * (static_cast<float>(c % 8 + 1) / 8.0f);
            sink->WriteSamples(channels_[c].Id, &sample, 1);
        }
    }
}

void TestMachine::SendCommand(const MusicCommand& command) {
    (void)command;
    // No-op: TestMachine is a synthetic infra-test fixture with no sound
    // driver to inject commands into.
}

std::uint64_t TestMachine::RenderCallCount() const {
    return render_call_count_;
}
