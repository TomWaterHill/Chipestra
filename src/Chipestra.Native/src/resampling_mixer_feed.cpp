// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "resampling_mixer_feed.h"

#include "mixer.h"
#include "soxr_sample_rate_converter.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Default converter: SoxrSampleRateConverter (libsoxr, LGPL-2.1-or-later,
// dynamically linked; see THIRD-PARTY-NOTICES.md), which has real
// anti-aliasing when a chip's native rate is above the canonical 192kHz.
ResamplingMixerFeed::ResamplingMixerFeed(ConverterFactory factory)
    : factory_(factory ? std::move(factory)
                       : [](std::uint32_t inRate, std::uint32_t outRate,
                            std::size_t leadingSilenceSamples) -> std::unique_ptr<SampleRateConverter> {
                             return std::make_unique<SoxrSampleRateConverter>(inRate, outRate, leadingSilenceSamples);
                         }) {}

SampleRateConverter& ResamplingMixerFeed::ConverterFor(ChannelId id, std::uint32_t nativeRate,
                                                        std::size_t leadingSilenceSamples) {
    auto it = converters_.find(id);
    if (it != converters_.end() && it->second->InputRateHz() == nativeRate) {
        return *it->second;
    }
    if (it != converters_.end()) {
        retired_zero_filled_samples_ += it->second->ZeroFilledSamples();
    }
    std::unique_ptr<SampleRateConverter> converter =
        factory_(nativeRate, Mixer::kCanonicalSampleRateHz, leadingSilenceSamples);
    SampleRateConverter& ref = *converter;
    converters_[id] = std::move(converter);
    return ref;
}

std::uint64_t ResamplingMixerFeed::ZeroFilledSamples() const {
    std::uint64_t total = retired_zero_filled_samples_;
    for (const auto& entry : converters_) {
        total += entry.second->ZeroFilledSamples();
    }
    return total;
}

std::size_t ResamplingMixerFeed::GroupDelaySamplesFor(std::uint32_t nativeRate) {
    if (nativeRate == 0 || nativeRate == Mixer::kCanonicalSampleRateHz) {
        return 0;  // passthrough: no converter, no delay
    }
    auto it = delay_samples_by_native_rate_.find(nativeRate);
    if (it != delay_samples_by_native_rate_.end()) {
        return it->second;
    }
    // Throwaway probe built through the same factory_ as real channels, so this
    // stays independent of any specific converter implementation. A converter
    // that doesn't model group delay contributes 0 (no compensation). Never used
    // for real audio.
    //
    // The preload is the lead the converter needs so that it never runs short of
    // output, not only its group delay: output arrives in bursts, and a channel
    // whose preload only just covers its own delay is left short whenever a burst
    // is late. Silence inserted at that point delays that one channel for good.
    // The margin covers a real feed whose per-block input counts differ slightly
    // from the probe's.
    std::unique_ptr<SampleRateConverter> probe = factory_(nativeRate, Mixer::kCanonicalSampleRateHz, 0);
    const std::size_t lead = probe->RequiredLeadSamples();
    const std::size_t delay = lead > 0 ? lead + kLeadMarginSamples : 0;
    delay_samples_by_native_rate_[nativeRate] = delay;
    return delay;
}

const LogicalChannelSink& ResamplingMixerFeed::Resample(const LogicalChannelSink& nativeSink,
                                                        const std::vector<LogicalChannel>& channels,
                                                        std::size_t canonicalFrameCount, std::mutex* channelsMutex) {
    canonical_.ClearAll();

    // Group-delay compensation: find the largest group delay among this
    // Machine's channels so every other channel can be padded up to match it,
    // keeping chips with different resample ratios in sync. Cheap after the
    // first call (memoized); a passthrough channel contributes 0.
    std::size_t targetDelaySamples = 0;
    for (const LogicalChannel& channel : channels) {
        targetDelaySamples = std::max(targetDelaySamples, GroupDelaySamplesFor(channel.NativeSampleRate));
    }

    for (const LogicalChannel& channel : channels) {
        if (!canonical_.HasChannel(channel.Id)) {
            canonical_.RegisterChannel(channel.Id);
        }

        const float* input = nullptr;
        std::size_t inputCount = 0;
        if (nativeSink.HasChannel(channel.Id)) {
            const LogicalChannelBuffer& buffer = nativeSink.ChannelBuffer(channel.Id);
            input = buffer.Data();
            inputCount = buffer.Size();
        }

        scratch_.assign(canonicalFrameCount, 0.0f);

        const std::uint32_t nativeRate = channel.NativeSampleRate;
        if (nativeRate == 0 || nativeRate == Mixer::kCanonicalSampleRateHz) {
            // Already canonical (or rate unknown): a copy, trimmed or zero-padded to exactly
            // canonicalFrameCount. When another channel of the Machine goes through a converter, this
            // channel is held back by the same delay (a line of targetDelaySamples frames, empty at the
            // start), so that all channels of the Machine stay in time.
            if (targetDelaySamples == 0) {
                const std::size_t copy = std::min(inputCount, canonicalFrameCount);
                for (std::size_t i = 0; i < copy; ++i) {
                    scratch_[i] = input[i];
                }
            } else {
                PassthroughDelay& line = passthrough_delays_[channel.Id];
                if (line.samples.size() != targetDelaySamples) {
                    line.samples.assign(targetDelaySamples, 0.0f);
                    line.position = 0;
                }
                for (std::size_t i = 0; i < canonicalFrameCount; ++i) {
                    scratch_[i] = line.samples[line.position];
                    line.samples[line.position] = i < inputCount ? input[i] : 0.0f;
                    if (++line.position == line.samples.size()) line.position = 0;
                }
            }
        } else {
            // Preload the full targetDelaySamples on every channel (not just the
            // difference to its own delay): a converter's output onset is
            // max(preload, ownDelay), not their sum, so preloading only the
            // difference collapses back to the channel's own delay when that
            // delay is close to the target. targetDelaySamples >= every
            // channel's own delay, so this aligns all channels.
            ConverterFor(channel.Id, nativeRate, targetDelaySamples)
                .Process(input, inputCount, scratch_.data(), canonicalFrameCount);
        }

        if (dc_block_) {
            ApplyDcBlock(channel.Id, scratch_.data(), scratch_.size());
        }
        if (channel.AnalogFilterGroup != AnalogFilterGroupId::None) {
            ApplyAnalogFilter(channel, scratch_.data(), scratch_.size());
        }

        canonical_.WriteSamples(channel.Id, scratch_.data(), scratch_.size());

        BuildRoutingCurve(channel, nativeSink, inputCount, targetDelaySamples, canonicalFrameCount, channelsMutex);
    }

    AdvanceAnalogFilterFade(canonicalFrameCount);

    return canonical_;
}

void ResamplingMixerFeed::BuildRoutingCurve(const LogicalChannel& channel, const LogicalChannelSink& nativeSink,
                                            std::size_t nativeCount, std::size_t targetDelaySamples,
                                            std::size_t canonicalFrameCount, std::mutex* channelsMutex) {
    RoutingTrack& track = routing_tracks_[channel.Id];
    const std::uint32_t rate = channel.NativeSampleRate;
    const bool converted = rate != 0 && rate != Mixer::kCanonicalSampleRateHz;
    // A channel that is not converted is held back by the same delay (see Resample()).
    const std::uint64_t delay = targetDelaySamples;
    // The output frame (before the delay) of a position counted in the channel's own samples.
    const auto toFrame = [&](std::uint64_t nativePosition) {
        return converted ? nativePosition * Mixer::kCanonicalSampleRateHz / rate : nativePosition;
    };

    RoutingValue snapshot;
    bool overridden = false;
    {
        std::unique_lock<std::mutex> lock;
        if (channelsMutex != nullptr) lock = std::unique_lock<std::mutex>(*channelsMutex);
        snapshot.gain = channel.RoutingGain;
        snapshot.pan = channel.Pan;
        snapshot.invert_left = channel.InvertLeft;
        overridden = channel.PanOverridden;
    }
    if (!track.initialized) {
        track.initialized = true;
        track.machine = snapshot;
        track.output = snapshot;
    }

    const auto queue = [&](std::uint64_t frame, const RoutingValue& value) {
        frame = std::max(frame, track.last_frame);
        track.pending.push_back(PendingRouting{frame, value});
        track.last_frame = frame;
        track.machine = value;
    };
    if (const auto* events = nativeSink.RoutingEvents(channel.Id)) {
        for (const LogicalChannelSink::RoutingEvent& event : *events) {
            RoutingValue value{event.gain, overridden ? track.machine.pan : event.pan, track.machine.invert_left};
            queue(toFrame(track.native_position + event.position) + delay, value);
        }
    }
    // A change the Machine did not mark: in effect from the start of the block.
    if (snapshot.gain != track.machine.gain || (!overridden && snapshot.pan != track.machine.pan) ||
        snapshot.invert_left != track.machine.invert_left) {
        RoutingValue value{snapshot.gain, overridden ? track.machine.pan : snapshot.pan, snapshot.invert_left};
        queue(track.canonical_position + delay, value);
    }

    LogicalChannelSink::RoutingCurve curve;
    curve.startGain = track.output.gain;
    curve.startPan = track.output.pan;
    curve.startInvertLeft = track.output.invert_left;
    const std::uint64_t end = track.canonical_position + canonicalFrameCount;
    while (!track.pending.empty() && track.pending.front().frame < end) {
        const PendingRouting change = track.pending.front();
        track.pending.pop_front();
        track.output = change.value;
        if (change.frame <= track.canonical_position) {
            curve.startGain = change.value.gain;
            curve.startPan = change.value.pan;
            curve.startInvertLeft = change.value.invert_left;
        } else {
            curve.changes.push_back(LogicalChannelSink::RoutingChange{
                static_cast<std::size_t>(change.frame - track.canonical_position), change.value.gain, change.value.pan,
                change.value.invert_left});
        }
    }
    track.native_position += nativeCount;
    track.canonical_position = end;
    canonical_.SetRoutingCurve(channel.Id, std::move(curve));
}

void ResamplingMixerFeed::Reset() {
    routing_tracks_.clear();
    passthrough_delays_.clear();
    for (const auto& entry : converters_) {
        retired_zero_filled_samples_ += entry.second->ZeroFilledSamples();
    }
    // Drops the converters instead of resetting them (see the header) so the
    // next Resample() reconstructs them with the group-delay compensation
    // re-seeded. The delay cache is kept: a rate's measured delay doesn't change
    // across a Reset(), and re-measuring on every track switch would be costly.
    converters_.clear();
    filter_states_.clear();
    dc_states_.clear();
}

void ResamplingMixerFeed::ApplyDcBlock(ChannelId id, float* data, std::size_t count) {
    static const double pole = std::exp(-2.0 * 3.14159265358979323846 * kDcBlockCutoffHz / Mixer::kCanonicalSampleRateHz);
    DcState& state = dc_states_[id];
    for (std::size_t i = 0; i < count; ++i) {
        const double x = data[i];
        state.output = state.frames++ < kDcBlockSettleFrames ? 0.0 : x - state.input + pole * state.output;
        state.input = x;
        data[i] = static_cast<float>(state.output);
    }
}

void ResamplingMixerFeed::SetAnalogFilterMode(std::uint32_t mode) {
    if (mode > CHIPESTRA_ANALOG_FILTER_MODEL2) mode = CHIPESTRA_ANALOG_FILTER_OFF;
    if (mode == analog_target_) return;
    // Start the crossfade from the weights the previous fade has reached so far.
    double current[3];
    const double t = analog_fade_pos_ >= kAnalogFilterFadeFrames
                         ? 1.0
                         : static_cast<double>(analog_fade_pos_) / static_cast<double>(kAnalogFilterFadeFrames);
    for (std::uint32_t m = 0; m < 3; ++m) {
        const double target = (m == analog_target_) ? 1.0 : 0.0;
        current[m] = analog_start_weights_[m] + (target - analog_start_weights_[m]) * t;
    }
    for (std::uint32_t m = 0; m < 3; ++m) analog_start_weights_[m] = current[m];
    analog_target_ = mode;
    analog_fade_pos_ = 0;
}

void ResamplingMixerFeed::AdvanceAnalogFilterFade(std::size_t count) {
    if (analog_fade_pos_ >= kAnalogFilterFadeFrames) return;
    analog_fade_pos_ += count;
    if (analog_fade_pos_ >= kAnalogFilterFadeFrames) {
        analog_fade_pos_ = kAnalogFilterFadeFrames;
        for (std::uint32_t m = 0; m < 3; ++m) analog_start_weights_[m] = (m == analog_target_) ? 1.0 : 0.0;
    }
}

void ResamplingMixerFeed::ApplyAnalogFilter(const LogicalChannel& channel, float* data, std::size_t count) {
    const bool fading = analog_fade_pos_ < kAnalogFilterFadeFrames;
    if (!fading && analog_target_ == CHIPESTRA_ANALOG_FILTER_OFF) return;  // exact pass-through

    if (!analog_stages_ready_) {
        for (std::uint32_t m = 0; m < 3; ++m) {
            analog_stages_[m] = analog_filter::StagesFor(m, static_cast<double>(Mixer::kCanonicalSampleRateHz));
        }
        analog_stages_ready_ = true;
    }
    ChannelFilterState& state = filter_states_[channel.Id];

    // Modes that can contribute during this block (weight > 0 at its start, or the target).
    bool needed[3];
    for (std::uint32_t m = 0; m < 3; ++m) needed[m] = analog_start_weights_[m] > 0.0 || m == analog_target_;

    for (std::size_t i = 0; i < count; ++i) {
        const double x = data[i];
        double y[3] = {x, 0.0, 0.0};
        for (std::uint32_t m = 1; m < 3; ++m) {
            if (needed[m]) y[m] = state.model[m].Process(analog_stages_[m], channel.AnalogFilterGroup, x);
        }
        double out;
        const std::size_t pos = analog_fade_pos_ + i;
        if (!fading || pos >= kAnalogFilterFadeFrames) {
            out = y[analog_target_];
        } else {
            const double t = static_cast<double>(pos) / static_cast<double>(kAnalogFilterFadeFrames);
            out = 0.0;
            for (std::uint32_t m = 0; m < 3; ++m) {
                const double target = (m == analog_target_) ? 1.0 : 0.0;
                const double w = analog_start_weights_[m] + (target - analog_start_weights_[m]) * t;
                if (w != 0.0) out += w * y[m];
            }
        }
        data[i] = static_cast<float>(out);
    }
}
