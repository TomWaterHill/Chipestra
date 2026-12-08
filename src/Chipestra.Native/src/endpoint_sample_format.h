// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "mixer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// The sample layouts the shared-mode output can write. Independent of windows.h so the choice and the
// conversion can be tested without an audio device.
enum class EndpointSampleKind {
    Unsupported,
    Float32,   // 32-bit IEEE float
    Pcm16,     // 16-bit integer
    Pcm24,     // 24-bit integer, packed in 3 bytes
    Pcm32,     // integer in a 32-bit container (24 or 32 valid bits, left-justified)
};

// `format_tag` is the WAVEFORMATEX tag: 1 = PCM, 3 = IEEE float, 0xFFFE = extensible. For the
// extensible tag the sub-format decides (`sub_format_is_float` / `sub_format_is_pcm`).
inline EndpointSampleKind ClassifyEndpointFormat(std::uint16_t format_tag, std::uint16_t container_bits,
                                                 bool sub_format_is_float, bool sub_format_is_pcm) {
    constexpr std::uint16_t kTagPcm = 0x0001;
    constexpr std::uint16_t kTagFloat = 0x0003;
    constexpr std::uint16_t kTagExtensible = 0xFFFE;
    const bool is_float = format_tag == kTagFloat || (format_tag == kTagExtensible && sub_format_is_float);
    const bool is_pcm = format_tag == kTagPcm || (format_tag == kTagExtensible && sub_format_is_pcm);
    if (is_float) {
        return container_bits == 32 ? EndpointSampleKind::Float32 : EndpointSampleKind::Unsupported;
    }
    if (is_pcm) {
        switch (container_bits) {
            case 16: return EndpointSampleKind::Pcm16;
            case 24: return EndpointSampleKind::Pcm24;
            case 32: return EndpointSampleKind::Pcm32;
            default: break;
        }
    }
    return EndpointSampleKind::Unsupported;
}

// Bytes of one sample of the layout.
inline std::size_t EndpointBytesPerSample(EndpointSampleKind kind) {
    switch (kind) {
        case EndpointSampleKind::Float32:
        case EndpointSampleKind::Pcm32: return 4;
        case EndpointSampleKind::Pcm24: return 3;
        case EndpointSampleKind::Pcm16: return 2;
        default: return 0;
    }
}

// Writes `frames` into `data` (frames.size() * channels samples): channel 0 = left, 1 = right, the
// others silence. The integer layouts clamp as a final safety net; the float layout does not (the mixer
// has already clamped). An unsupported layout writes silence of `fallback_bytes_per_sample`.
inline void WriteEndpointFrames(EndpointSampleKind kind, std::uint8_t* data, const std::vector<StereoFrame>& frames,
                                std::uint16_t channels, std::size_t fallback_bytes_per_sample) {
    auto sample_of = [](const StereoFrame& frame, std::uint16_t ch) {
        return ch == 0 ? frame.left : (ch == 1 ? frame.right : 0.0f);
    };
    switch (kind) {
        case EndpointSampleKind::Float32: {
            auto* out = reinterpret_cast<float*>(data);
            for (const StereoFrame& frame : frames) {
                for (std::uint16_t ch = 0; ch < channels; ++ch) {
                    *out++ = sample_of(frame, ch);
                }
            }
            return;
        }
        case EndpointSampleKind::Pcm16: {
            auto* out = reinterpret_cast<std::int16_t*>(data);
            for (const StereoFrame& frame : frames) {
                for (std::uint16_t ch = 0; ch < channels; ++ch) {
                    float scaled = sample_of(frame, ch) * 32767.0f;
                    scaled = std::min(scaled, 32767.0f);
                    scaled = std::max(scaled, -32768.0f);
                    *out++ = static_cast<std::int16_t>(scaled);
                }
            }
            return;
        }
        case EndpointSampleKind::Pcm24: {
            for (const StereoFrame& frame : frames) {
                for (std::uint16_t ch = 0; ch < channels; ++ch) {
                    double scaled = static_cast<double>(sample_of(frame, ch)) * 8388607.0;
                    scaled = std::min(scaled, 8388607.0);
                    scaled = std::max(scaled, -8388608.0);
                    const std::int32_t value = static_cast<std::int32_t>(scaled);
                    *data++ = static_cast<std::uint8_t>(value & 0xFF);
                    *data++ = static_cast<std::uint8_t>((value >> 8) & 0xFF);
                    *data++ = static_cast<std::uint8_t>((value >> 16) & 0xFF);
                }
            }
            return;
        }
        case EndpointSampleKind::Pcm32: {
            auto* out = reinterpret_cast<std::int32_t*>(data);
            for (const StereoFrame& frame : frames) {
                for (std::uint16_t ch = 0; ch < channels; ++ch) {
                    double scaled = static_cast<double>(sample_of(frame, ch)) * 2147483647.0;
                    scaled = std::min(scaled, 2147483647.0);
                    scaled = std::max(scaled, -2147483648.0);
                    *out++ = static_cast<std::int32_t>(scaled);
                }
            }
            return;
        }
        case EndpointSampleKind::Unsupported:
            break;
    }
    std::memset(data, 0, frames.size() * channels * fallback_bytes_per_sample);
}

