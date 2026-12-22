// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "routing_timeline_tests.h"

#include "chipestra_abi.h"
#include "mixer.h"
#include "resampling_mixer_feed.h"
#include "test_support.h"

#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <vector>

namespace {

constexpr std::size_t kBlock = Mixer::kBlockSizeFrames;
constexpr std::size_t kLead = 1000;                                   // the fake converter's own delay
constexpr std::size_t kDelay = kLead + ResamplingMixerFeed::kLeadMarginSamples;
constexpr std::uint32_t kRate = 48000;                                 // 4 canonical frames per sample
constexpr std::size_t kNativePerBlock = kBlock / 4;

// Sample-and-hold converter with a fixed delay: the content comes out `leadingSilence` frames late.
class HoldConverter final : public SampleRateConverter {
public:
    HoldConverter(std::uint32_t inRate, std::size_t leadingSilence)
        : ratio_(Mixer::kCanonicalSampleRateHz / inRate), queue_(leadingSilence, 0.0f), in_rate_(inRate) {}
    void Process(const float* input, std::size_t inputCount, float* output, std::size_t outputCount) override {
        for (std::size_t i = 0; i < inputCount; ++i) {
            for (std::uint32_t k = 0; k < ratio_; ++k) queue_.push_back(input[i]);
        }
        for (std::size_t i = 0; i < outputCount; ++i) {
            if (queue_.empty()) {
                output[i] = 0.0f;
            } else {
                output[i] = queue_.front();
                queue_.pop_front();
            }
        }
    }
    void Reset() override { queue_.clear(); }
    std::uint32_t InputRateHz() const override { return in_rate_; }
    std::uint32_t OutputRateHz() const override { return Mixer::kCanonicalSampleRateHz; }
    std::size_t RequiredLeadSamples() override { return kLead; }

private:
    std::uint32_t ratio_;
    std::deque<float> queue_;
    std::uint32_t in_rate_;
};

ResamplingMixerFeed::ConverterFactory Factory() {
    return [](std::uint32_t inRate, std::uint32_t, std::size_t lead) -> std::unique_ptr<SampleRateConverter> {
        return std::make_unique<HoldConverter>(inRate, lead);
    };
}

LogicalChannel MakeChannel(ChannelId id, std::uint32_t rate) {
    LogicalChannel channel;
    channel.Id = id;
    channel.NativeSampleRate = rate;
    return channel;
}

// One channel at 48 kHz with constant input 1.0, plus (optionally) a 192 kHz channel so the machine has both kinds.
struct Harness {
    ResamplingMixerFeed feed{Factory()};
    Mixer mixer;
    std::vector<LogicalChannel> channels;
    LogicalChannelSink native;
    std::vector<StereoFrame> mixed;  // everything mixed so far

    explicit Harness(bool withPassthrough) {
        channels.push_back(MakeChannel(0, kRate));
        native.RegisterChannel(0);
        if (withPassthrough) {
            channels.push_back(MakeChannel(1, 0));
            native.RegisterChannel(1);
        }
    }

    // Runs one block. `mark` may add routing events for the block (positions in the channel's own samples).
    template <class Fn>
    void Block(Fn mark) {
        native.ClearAll();
        const std::vector<float> samples(kNativePerBlock, 1.0f);
        native.WriteSamples(0, samples.data(), samples.size());
        if (channels.size() > 1) {
            const std::vector<float> passthrough(kBlock, 1.0f);
            native.WriteSamples(1, passthrough.data(), passthrough.size());
        }
        mark(native);
        const LogicalChannelSink& canonical = feed.Resample(native, channels, kBlock);
        std::vector<StereoFrame> out;
        mixer.MixBlock(canonical, channels, kBlock, out);
        mixed.insert(mixed.end(), out.begin(), out.end());
    }
};

}  // namespace

void RoutingTimelineGainChangeLandsOnTheDelayedAudio() {
    Harness h(false);
    h.channels[0].Pan = -1.0f;  // all to the left, so the left value is the gain
    for (int b = 0; b < 24; ++b) {
        h.Block([&](LogicalChannelSink& sink) {
            if (b == 1) {
                h.channels[0].RoutingGain = 0.25f;  // the Machine's value after the write
                sink.AddRoutingEvent(0, 32, 0.25f, -1.0f);
            }
        });
    }
    // The change was written after 32 samples of block 1: output frame kBlock + 128, plus the audio delay.
    const std::size_t change = kBlock + 128 + kDelay;
    Check(h.mixed[kDelay + 10].left == 1.0f, "gain change: the delayed audio starts at the original gain");
    Check(h.mixed[change - 1].left == 1.0f, "gain change: the last frame before the change keeps the original gain");
    Check(h.mixed[change].left == 0.25f, "gain change: the first frame of the change has the new gain");
    Check(h.mixed[change + 300].left == 0.25f, "gain change: it stays");
    Check(h.mixed[kDelay - 1].left == 0.0f, "gain change: before the delay there is silence");
}

void RoutingTimelinePanChangeSwitchesSidesAtTheSameFrame() {
    Harness h(false);
    h.channels[0].Pan = 1.0f;  // right
    for (int b = 0; b < 24; ++b) {
        h.Block([&](LogicalChannelSink& sink) {
            if (b == 2) {
                h.channels[0].Pan = -1.0f;
                sink.AddRoutingEvent(0, 16, 1.0f, -1.0f);
            }
        });
    }
    const std::size_t change = 2 * kBlock + 64 + kDelay;
    Check(h.mixed[change - 1].right == 1.0f && h.mixed[change - 1].left == 0.0f, "pan change: the right side before the change");
    Check(h.mixed[change].left == 1.0f && h.mixed[change].right == 0.0f, "pan change: the left side from the change on");
}

void RoutingTimelinePassedThroughChannelKeepsTimeWithTheConvertedOnes() {
    Harness h(true);
    for (int b = 0; b < 24; ++b) {
        h.Block([&](LogicalChannelSink& sink) {
            if (b == 1) {
                h.channels[1].RoutingGain = 0.5f;
                sink.AddRoutingEvent(1, 100, 0.5f, 0.0f);
            }
        });
    }
    // Both channels start after kDelay frames (the passed-through channel is held back like the converted one), and the gain
    // change at position 100 of block 1 takes effect kDelay frames later, at the same frame of the audio.
    Check(h.mixed[kDelay - 1].left == 0.0f && h.mixed[kDelay].left == 1.0f, "passed through: its audio starts together with the converted channel's");
    const std::size_t at = kBlock + 100 + kDelay;
    Check(h.mixed[at - 1].left == 1.0f, "passed through: original gain before the change");
    Check(h.mixed[at].left == 0.75f && h.mixed[at].right == 0.75f, "passed through: the change lands on the delayed audio");
}

void RoutingTimelineUnmarkedChangeFollowsTheAudioDelay() {
    Harness h(false);
    h.channels[0].Pan = -1.0f;
    for (int b = 0; b < 24; ++b) {
        h.Block([&](LogicalChannelSink&) {
            if (b == 3) h.channels[0].RoutingGain = 0.5f;  // not marked: in effect from the start of the block
        });
    }
    const std::size_t change = 3 * kBlock + kDelay;
    Check(h.mixed[change - 1].left == 1.0f, "unmarked change: original gain before block start + delay");
    Check(h.mixed[change].left == 0.5f, "unmarked change: new gain from block start + delay");
}

void RoutingTimelineInvertLeftNegatesTheLeftSideAtTheDelayedFrame() {
    Harness h(false);
    h.channels[0].Pan = 0.0f;
    for (int b = 0; b < 24; ++b) {
        h.Block([&](LogicalChannelSink&) {
            if (b == 3) h.channels[0].InvertLeft = true;  // not marked: in effect from the start of the block
        });
    }
    const std::size_t change = 3 * kBlock + kDelay;
    Check(h.mixed[change - 1].left == 0.5f && h.mixed[change - 1].right == 0.5f, "invert left: both sides positive before the change");
    Check(h.mixed[change].left == -0.5f, "invert left: the left side is negated from block start + delay");
    Check(h.mixed[change].right == 0.5f, "invert left: the right side is not touched");
}

void RoutingTimelineConstantRoutingMixesBitIdenticallyToTheDirectPath() {
    Harness h(false);
    h.channels[0].RoutingGain = 0.3f;
    h.channels[0].Pan = 0.2f;
    h.channels[0].Gain = 0.8f;
    bool identical = true;
    for (int b = 0; b < 6; ++b) {
        h.native.ClearAll();
        std::vector<float> samples(kNativePerBlock);
        for (std::size_t i = 0; i < samples.size(); ++i) samples[i] = 0.01f * static_cast<float>((i * 7 + b) % 31) - 0.15f;
        h.native.WriteSamples(0, samples.data(), samples.size());
        const LogicalChannelSink& canonical = h.feed.Resample(h.native, h.channels, kBlock);
        std::vector<StereoFrame> withCurve;
        h.mixer.MixBlock(canonical, h.channels, kBlock, withCurve);
        LogicalChannelSink plain;
        plain.RegisterChannel(0);
        plain.WriteSamples(0, canonical.ChannelBuffer(0).Data(), kBlock);
        std::vector<StereoFrame> direct;
        std::vector<LogicalChannel> copy = h.channels;
        h.mixer.MixBlock(plain, copy, kBlock, direct);
        if (std::memcmp(withCurve.data(), direct.data(), kBlock * sizeof(StereoFrame)) != 0) identical = false;
    }
    Check(identical, "constant routing: the mix with a routing curve is bit-identical to the mix without");
}

void RoutingTimelineUiPanOverrideIsReadLive() {
    Harness h(false);
    h.channels[0].Pan = 1.0f;
    for (int b = 0; b < 12; ++b) {
        h.Block([&](LogicalChannelSink&) {
            if (b == 8) {
                h.channels[0].PanOverridden = true;
                h.channels[0].Pan = -1.0f;  // the UI
            }
        });
    }
    const std::size_t at = 8 * kBlock + 10;
    Check(h.mixed[at].left == 1.0f && h.mixed[at].right == 0.0f, "pan override: the UI's pan is applied at once, not delayed");
}
