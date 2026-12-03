// license:BSD-3-Clause
// copyright-holders:Hiromitsu Shioya, Olivier Galibert
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/segapcm.cpp
//   src/devices/sound/segapcm.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#include "devices/sound/segapcm/segapcm_discrete_device_adapter.h"

#include <algorithm>
#include <utility>

SegaPcmDiscreteDeviceAdapter::SegaPcmDiscreteDeviceAdapter(std::vector<std::uint8_t> sampleRom)
    : sample_rom_(std::move(sampleRom)) {
    Reset();
}

void SegaPcmDiscreteDeviceAdapter::Reset() {
    for (Voice& voice : voices_) {
        voice = Voice{};
    }
    std::fill(std::begin(register_ram_), std::end(register_ram_), std::uint8_t{0xFF});
    partial_master_clocks_ = 0;
    generated_samples_ = 0;
}

void SegaPcmDiscreteDeviceAdapter::WriteRegister(std::uint8_t offset, std::uint8_t value) {
    const std::uint32_t voiceIndex = (offset >> 3) & 0x07u;
    const std::uint8_t reg = offset & 0xC7u;
    Voice& voice = voices_[voiceIndex];
    // The whole window is also plain RAM under the handlers (MAME maps 0x00-0xFF
    // as .ram() first); the voice registers are handled in addition.
    register_ram_[offset] = value;
    switch (reg) {
        case 0x42:
            voice.lvol = value;
            break;
        case 0x43:
            voice.rvol = value;
            break;
        case 0x44:
            voice.loop = static_cast<std::uint16_t>((voice.loop & 0xFF00u) | value);
            break;
        case 0x45:
            voice.loop = static_cast<std::uint16_t>((voice.loop & 0x00FFu) | (static_cast<std::uint16_t>(value) << 8));
            break;
        case 0x46:
            voice.end = value;
            break;
        case 0x47:
            voice.freq = value;
            break;
        case 0xC4:
            voice.addr = (voice.addr & ~(std::uint32_t{0xFF} << 8)) | (static_cast<std::uint32_t>(value) << 8);
            break;
        case 0xC5:
            voice.addr = (voice.addr & ~(std::uint32_t{0xFF} << 16)) | (static_cast<std::uint32_t>(value) << 16);
            break;
        case 0xC6:
            voice.ctrl = value;
            break;
        default:
            break;
    }
}

std::uint8_t SegaPcmDiscreteDeviceAdapter::ReadRegister(std::uint8_t offset) const {
    const std::uint32_t voiceIndex = (offset >> 3) & 0x07u;
    const std::uint8_t reg = offset & 0xC7u;
    const Voice& voice = voices_[voiceIndex];
    switch (reg) {
        case 0x42:
            return voice.lvol;
        case 0x43:
            return voice.rvol;
        case 0x44:
            return static_cast<std::uint8_t>(voice.loop & 0xFFu);
        case 0x45:
            return static_cast<std::uint8_t>((voice.loop >> 8) & 0xFFu);
        case 0x46:
            return voice.end;
        case 0x47:
            return voice.freq;
        case 0xC4:
            return static_cast<std::uint8_t>((voice.addr >> 8) & 0xFFu);
        case 0xC5:
            return static_cast<std::uint8_t>((voice.addr >> 16) & 0xFFu);
        case 0xC6:
            return voice.ctrl;
        default:
            return register_ram_[offset];
    }
}

std::uint8_t SegaPcmDiscreteDeviceAdapter::Read8(std::uint64_t offset) const {
    return ReadRegister(static_cast<std::uint8_t>(offset & 0xFFu));
}

void SegaPcmDiscreteDeviceAdapter::Write8(std::uint64_t offset, std::uint8_t value) {
    WriteRegister(static_cast<std::uint8_t>(offset & 0xFFu), value);
}

std::uint8_t SegaPcmDiscreteDeviceAdapter::ReadSample(std::uint32_t byteAddr) const {
    if (sample_rom_.empty()) {
        return 0x80;  // unsigned-PCM midpoint == silence
    }
    return sample_rom_[byteAddr % sample_rom_.size()];
}

void SegaPcmDiscreteDeviceAdapter::TickVoice(Voice& voice, std::int32_t& lout, std::int32_t& rout) const {
    // Ported from MAME segapcm_base_device::voice_t::tick(). The address counter
    // is 24-bit; stale high bits are masked up front.
    voice.addr &= 0xFFFFFFu;

    lout = 0;
    rout = 0;

    if ((voice.ctrl & 0x01u) == 0) {  // voice enabled
        if ((voice.addr >> 16) == voice.end) {
            if ((voice.ctrl & 0x02u) != 0) {  // loop disabled -> stop
                voice.ctrl |= 0x01u;
                return;
            }
            voice.addr = static_cast<std::uint32_t>(voice.loop) << 8;
        }

        const int sample = static_cast<int>(ReadSample(voice.addr >> 8)) - 0x80;
        lout = sample * (voice.lvol & 0x7f);
        rout = sample * (voice.rvol & 0x7f);
        voice.addr = (voice.addr + voice.freq) & 0xFFFFFFu;
    } else {
        voice.addr &= 0xFFFF00u;
    }
}

std::size_t SegaPcmDiscreteDeviceAdapter::Render(std::uint64_t masterClocks,
                                                std::vector<std::vector<float>>& voiceSamples) {
    const std::uint64_t available = partial_master_clocks_ + masterClocks;
    const std::size_t sampleCount = static_cast<std::size_t>(available / kOutputClockDivider);
    partial_master_clocks_ = available % kOutputClockDivider;

    for (std::size_t s = 0; s < sampleCount; ++s) {
        for (std::uint32_t v = 0; v < kVoiceCount; ++v) {
            std::int32_t lout = 0;
            std::int32_t rout = 0;
            TickVoice(voices_[v], lout, rout);
            // lout = waveform * lvol, rout = waveform * rvol: divide the two back
            // out to recover the raw waveform, normalized to [-1, 1].
            const std::int32_t volSum = (voices_[v].lvol & 0x7f) + (voices_[v].rvol & 0x7f);
            const float mono =
                volSum > 0 ? (static_cast<float>(lout + rout) / static_cast<float>(volSum)) * (1.0f / 128.0f) : 0.0f;
            voiceSamples[v].push_back(mono);
        }
        ++generated_samples_;
    }
    return sampleCount;
}

std::uint64_t SegaPcmDiscreteDeviceAdapter::GeneratedSampleCount() const { return generated_samples_; }

std::uint8_t SegaPcmDiscreteDeviceAdapter::VoiceVolumeLeft(std::uint32_t voice) const {
    return voice < kVoiceCount ? static_cast<std::uint8_t>(voices_[voice].lvol & 0x7f) : 0;
}

std::uint8_t SegaPcmDiscreteDeviceAdapter::VoiceVolumeRight(std::uint32_t voice) const {
    return voice < kVoiceCount ? static_cast<std::uint8_t>(voices_[voice].rvol & 0x7f) : 0;
}
