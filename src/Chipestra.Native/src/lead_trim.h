// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "chipestra_abi.h"

// Drops the silence a sound program leaves between a song request and the first sound (<game trim_lead="true">).
// Armed by a new song request. While armed, a rendered block in which no channel reaches the threshold is dropped;
// the first block that reaches it ends the trimming and is kept whole, so nothing above the threshold is lost.
// The level is measured before mute, channel gain, pan and the master volume.
class LeadTrim {
public:
    static constexpr float kThreshold = 3.1623e-4f;              // -70 dBFS
    static constexpr std::uint64_t kMaxSkipFrames = 10 * 192000;  // a song that stays silent this long is not trimmed further

    void Arm() noexcept {
        armed_ = true;
        skipped_frames_ = 0;
    }
    bool Armed() const noexcept { return armed_; }
    std::uint64_t SkippedFrames() const noexcept { return skipped_frames_; }

    // `canonical` holds the block of `frames` output frames of every channel. True: drop this block.
    bool ShouldSkip(const LogicalChannelSink& canonical, const std::vector<LogicalChannel>& channels, std::size_t frames) {
        if (!armed_) return false;
        for (const LogicalChannel& channel : channels) {
            if (!canonical.HasChannel(channel.Id)) continue;
            const LogicalChannelBuffer& buffer = canonical.ChannelBuffer(channel.Id);
            for (std::size_t i = 0; i < buffer.Size(); ++i) {
                if (std::fabs(buffer.Data()[i] * channel.RoutingGain) >= kThreshold) {
                    armed_ = false;
                    return false;
                }
            }
        }
        if (skipped_frames_ + frames > kMaxSkipFrames) {
            armed_ = false;
            return false;
        }
        skipped_frames_ += frames;
        return true;
    }

private:
    bool armed_ = false;
    std::uint64_t skipped_frames_ = 0;
};

