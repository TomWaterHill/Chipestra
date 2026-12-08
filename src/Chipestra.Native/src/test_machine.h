// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"

#include <cstddef>
#include <cstdint>
#include <vector>

// TestMachine - a synthetic IMachine used to validate the Native Runtime's
// instance/Machine lifecycle and TestMachine->Mixer->Output data flow without any ROM
// or real audio device. It performs no emulation of its own: Render increments a counter
// and writes a fixed, deterministic waveform into its one LogicalChannel.
class TestMachine final : public IMachine {
public:
    // channelCount > 1 builds a many-channel fixture (used to exercise the Channel Meter UI with 66 / 130
    // channels): channel 0 keeps the original pattern, and every further channel plays the same pattern at
    // its own fixed amplitude. The default (1 channel) renders exactly as before.
    explicit TestMachine(std::size_t channelCount = 1);

    // The ChannelId TestMachine registers with its sink in Initialize() and
    // writes to in Render(). Fixed since TestMachine only ever has one
    // channel (LogicalChannels().size() == 1).
    static constexpr ChannelId kChannelId = 0;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;

    // Test-only observation point: total Render calls since the last Reset
    // (or since Initialize, if Reset hasn't been called yet).
    std::uint64_t RenderCallCount() const;

    // Test-only: every Render() after the first `blocks` calls of a TestMachine throws std::runtime_error
    // (process-wide, applies to every TestMachine). A negative value (the default) switches it off.
    static void SetRenderFailureAfterBlocksForTest(std::int64_t blocks);

    // Test-only: the Pan (and DefaultPan) the first channel of every TestMachine built afterwards starts with
    // (process-wide; 0, the default, is the centre).
    static void SetFirstChannelPanForTest(float pan);

private:
    std::uint64_t render_call_count_ = 0;
    std::vector<LogicalChannel> channels_;
};
