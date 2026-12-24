// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "analog_filter.h"
#include "sample_rate_converter.h"
#include "chipestra_abi.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

// ResamplingMixerFeed - the pipeline stage between a Machine's native-rate
// Render() output and the Mixer. A Machine writes each LogicalChannel's samples
// into a LogicalChannelSink at that channel's own native rate
// (LogicalChannel::NativeSampleRate); this stage resamples every channel to the
// canonical mix rate (Mixer::kCanonicalSampleRateHz) so the Mixer only ever
// sees one rate.
//
// It owns one SampleRateConverter per channel and keeps that state across
// blocks, so block boundaries stay continuous. A channel whose NativeSampleRate
// is 0 or already equal to the canonical rate is passed through unchanged
// (still trimmed/zero-padded to exactly the requested frame count).
class ResamplingMixerFeed {
public:
    // Factory for the converter used per channel. Defaults to
    // SoxrSampleRateConverter; injectable so a different resampler can be
    // dropped in (or a test can substitute one) without changing this class.
    // `leadingSilenceSamples` is the group-delay compensation: output-rate samples
    // of silence the constructed converter should emit before any real content,
    // so its content is delayed to match the channel with the largest group
    // delay. A converter type that doesn't support this can ignore it.
    using ConverterFactory = std::function<std::unique_ptr<SampleRateConverter>(
        std::uint32_t inRate, std::uint32_t outRate, std::size_t leadingSilenceSamples)>;

    explicit ResamplingMixerFeed(ConverterFactory factory = {});

    // Resamples every channel in `channels` from its NativeSampleRate to the
    // canonical rate and returns a sink holding exactly `canonicalFrameCount`
    // samples per channel. The returned reference is owned by this object and
    // stays valid until the next Resample()/Reset() call.
    //
    // It also turns each channel's routing (RoutingGain and Pan) into a routing curve in canonical frames
    // (LogicalChannelSink::RoutingCurve, stored in the returned sink for the Mixer). A routing change a Machine
    // marked with AddRoutingEvent() lands at the canonical frame of the output sample it was marked at; a change the
    // Machine did not mark (the RoutingGain or Pan of the LogicalChannel differs from the last value seen) is taken to
    // have been in effect from the start of the block. Both are delayed by the group delay the channel's audio gets,
    // so a volume or pan change reaches the output together with the sound it belongs to. A channel that is passed
    // through unchanged gets no delay on its routing either. `channelsMutex`, when given, guards the reads of
    // RoutingGain, Pan and PanOverridden (the UI writes Pan under it).
    const LogicalChannelSink& Resample(const LogicalChannelSink& nativeSink,
                                       const std::vector<LogicalChannel>& channels,
                                       std::size_t canonicalFrameCount, std::mutex* channelsMutex = nullptr);

    // Drops every channel's converter entirely (not just its phase) - call when
    // playback (re)starts or the Machine is reset, so the next block begins a
    // fresh stream. Converters are dropped rather than reset because the
    // group-delay compensation is pre-loaded only at construction; the next use
    // must go back through the factory to have it re-applied.
    void Reset();

    // Selects the console analog-stage filter (a ChipestraAnalogFilterMode value) applied, after
    // resampling, to the channels whose AnalogFilterGroup is not None. A change crossfades over
    // kAnalogFilterFadeFrames canonical frames; Off is an exact pass-through. Not thread-safe: call
    // from the thread that calls Resample().
    void SetAnalogFilterMode(std::uint32_t mode);
    static constexpr std::size_t kAnalogFilterFadeFrames = 3840;  // 20 ms at the canonical rate

    // DC block: a first-order high-pass on every channel, after resampling, for a board whose sound carries a constant
    // offset. Off (the initial state) leaves the samples untouched. Not thread-safe: as SetAnalogFilterMode().
    void SetDcBlock(bool enabled) { dc_block_ = enabled; }
    static constexpr double kDcBlockCutoffHz = 5.0;
    // For this long after a start (Reset) the filter only follows the signal and the channel is silent: a board's effect
    // program switches the offset on in one step about 52 ms into the stream, which a high-pass alone would turn into a
    // click. The first sound of a board comes after 55 ms.
    static constexpr std::uint64_t kDcBlockSettleFrames = 10368;   // 54 ms at the canonical rate

    // Total canonical samples that the converters had to fill with silence
    // because they had not delivered enough output (including converters
    // dropped by Reset()). Any shortfall delays that channel against the others
    // for good, so playback is expected to keep this at 0.
    std::uint64_t ZeroFilledSamples() const;

    // Extra leading silence on top of the measured lead (canonical samples).
    static constexpr std::size_t kLeadMarginSamples = 512;

private:
    void BuildRoutingCurve(const LogicalChannel& channel, const LogicalChannelSink& nativeSink, std::size_t nativeCount,
                           std::size_t targetDelaySamples, std::size_t canonicalFrameCount, std::mutex* channelsMutex);
    void ApplyAnalogFilter(const LogicalChannel& channel, float* data, std::size_t count);
    void AdvanceAnalogFilterFade(std::size_t count);
    void ApplyDcBlock(ChannelId id, float* data, std::size_t count);

    SampleRateConverter& ConverterFor(ChannelId id, std::uint32_t nativeRate, std::size_t leadingSilenceSamples);

    // Per-native-rate steady-state group delay, memoized because measuring it
    // feeds a calibration signal through a throwaway converter. Caching by rate
    // alone (not per channel) lets channels with the same rate share the result.
    std::size_t GroupDelaySamplesFor(std::uint32_t nativeRate);

    std::uint64_t retired_zero_filled_samples_ = 0;  // shortfalls of converters already dropped
    ConverterFactory factory_;
    LogicalChannelSink canonical_;
    std::unordered_map<ChannelId, std::unique_ptr<SampleRateConverter>> converters_;
    std::unordered_map<std::uint32_t, std::size_t> delay_samples_by_native_rate_;
    std::vector<float> scratch_;

    // Routing of one channel along the audio stream (see Resample()).
    struct RoutingValue {
        float gain = 1.0f;
        float pan = 0.0f;
        bool invert_left = false;
    };
    struct PendingRouting {
        std::uint64_t frame;  // canonical frame of the output stream at which the value takes effect
        RoutingValue value;
    };
    struct RoutingTrack {
        bool initialized = false;
        std::uint64_t native_position = 0;     // native samples of the channel consumed before this block
        std::uint64_t canonical_position = 0;  // canonical frames produced before this block
        std::uint64_t last_frame = 0;          // frame of the latest queued change (changes stay in order)
        RoutingValue machine;                  // the value the Machine last set (marked or seen)
        RoutingValue output;                   // the value in effect at the start of the next block
        std::deque<PendingRouting> pending;
    };
    std::unordered_map<ChannelId, RoutingTrack> routing_tracks_;

    // The delay line of a channel that is not converted (see Resample()).
    struct PassthroughDelay {
        std::vector<float> samples;
        std::size_t position = 0;
    };
    std::unordered_map<ChannelId, PassthroughDelay> passthrough_delays_;

    struct DcState {
        double input = 0.0;
        double output = 0.0;
        std::uint64_t frames = 0;   // frames seen since the start
    };
    bool dc_block_ = false;
    std::unordered_map<ChannelId, DcState> dc_states_;

    // Analog filter: weights of {Off, Model 1, Model 2} at the start of the current fade and the
    // target mode; analog_fade_pos_ counts the canonical frames already faded.
    struct ChannelFilterState {
        analog_filter::ChannelState model[3];
    };
    std::uint32_t analog_target_ = 0;
    double analog_start_weights_[3] = {1.0, 0.0, 0.0};
    std::size_t analog_fade_pos_ = kAnalogFilterFadeFrames;
    analog_filter::Stages analog_stages_[3];
    bool analog_stages_ready_ = false;
    std::unordered_map<ChannelId, ChannelFilterState> filter_states_;
};
