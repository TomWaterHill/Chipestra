// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria,Aaron Giles
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/namco.cpp
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#include "namco_wsg_device_adapter.h"

#include <algorithm>

NamcoWsgDeviceAdapter::NamcoWsgDeviceAdapter(Type type, std::vector<std::uint8_t> waveRom)
    : type_(type), voiceCount_(type == Type::Wsg3 ? 3u : 8u) {
    waveRom.resize(kWaveRomSize, 0);
    std::copy(waveRom.begin(), waveRom.end(), waveRom_.begin());
    Configure(24000);
    Reset();
}

void NamcoWsgDeviceAdapter::Reset() {
    registers_.fill(0);
    for (Voice& voice : voices_) voice = Voice{};
    soundEnable_ = true;
}

void NamcoWsgDeviceAdapter::Configure(std::uint32_t clockHz) {
    int multiple = 0;
    std::uint64_t internal = clockHz;
    while (internal < 192000) {
        internal *= 2;
        ++multiple;
    }
    fracBits_ = multiple + 15;
    outputSamplesPerClock_ = 1u << multiple;
}

std::uint8_t NamcoWsgDeviceAdapter::ReadRegister(std::uint16_t offset) const {
    return offset < registers_.size() ? registers_[offset] : 0;
}

void NamcoWsgDeviceAdapter::WriteRegister(std::uint16_t offset, std::uint8_t value) {
    if (offset >= registers_.size()) return;
    if (type_ == Type::Wsg3) {
        if (offset >= 0x20) return;
        value &= 0x0F;
        if (registers_[offset] == value) return;
        registers_[offset] = value;
        int ch;
        if (offset < 0x10) ch = (offset - 5) / 5;
        else if (offset == 0x10) ch = 0;
        else ch = (offset - 0x11) / 5;
        if (ch < 0 || ch >= static_cast<int>(voiceCount_)) return;
        Voice& voice = voices_[ch];
        switch (offset - ch * 5) {
            case 0x05:
                voice.waveformSelect = value & 7;
                break;
            case 0x10:
            case 0x11:
            case 0x12:
            case 0x13:
            case 0x14:
                // 20 bit frequency; the first voice has extra low bits (register 0x10)
                voice.frequency = (ch == 0) ? registers_[0x10] : 0;
                voice.frequency += static_cast<std::uint32_t>(registers_[ch * 5 + 0x11]) << 4;
                voice.frequency += static_cast<std::uint32_t>(registers_[ch * 5 + 0x12]) << 8;
                voice.frequency += static_cast<std::uint32_t>(registers_[ch * 5 + 0x13]) << 12;
                voice.frequency += static_cast<std::uint32_t>(registers_[ch * 5 + 0x14]) << 16;
                break;
            case 0x15:
                voice.volume[0] = value;
                break;
            default:
                break;
        }
        return;
    }
    if (registers_[offset] == value) return;
    registers_[offset] = value;
    if (type_ == Type::Namco15xx) {
        const std::uint32_t ch = offset >> 3;
        if (ch >= voiceCount_) return;
        Voice& voice = voices_[ch];
        switch (offset & 7) {
            case 0x02:
                // Grobda writes here with a frequency of 0 to use a voice as a 4-bit DAC: set the upper counter bits.
                voice.counter &= (1u << fracBits_) - 1u;
                voice.counter |= static_cast<std::uint32_t>(value & 0x1F) << fracBits_;
                break;
            case 0x03:
                voice.volume[0] = value & 0x0F;
                break;
            case 0x06:
                voice.waveformSelect = (value >> 4) & 7;
                [[fallthrough]];
            case 0x04:
            case 0x05:
                voice.frequency = registers_[ch * 8 + 0x04];
                voice.frequency += static_cast<std::uint32_t>(registers_[ch * 8 + 0x05]) << 8;
                voice.frequency += static_cast<std::uint32_t>(registers_[ch * 8 + 0x06] & 15) << 16;
                break;
            default:
                break;
        }
        return;
    }
    // PolePos
    const std::uint32_t ch = (offset & 0x1F) >> 2;
    Voice& voice = voices_[ch];
    switch (offset & 0x23) {
        case 0x00:
        case 0x01:
            voice.frequency = registers_[ch * 4 + 0x00];
            voice.frequency += static_cast<std::uint32_t>(registers_[ch * 4 + 0x01]) << 8;
            break;
        case 0x23:
            voice.waveformSelect = value & 7;
            [[fallthrough]];
        case 0x02:
        case 0x03:
            voice.volume[0] = registers_[ch * 4 + 0x03] >> 4;
            voice.volume[1] = registers_[ch * 4 + 0x03] & 0x0F;
            voice.volume[2] = registers_[ch * 4 + 0x23] >> 4;
            voice.volume[3] = registers_[ch * 4 + 0x02] >> 4;
            // when the 54XX or the 52XX is selected for the voice, the wavetable is silenced
            if (registers_[ch * 4 + 0x23] & 8) voice.volume[0] = voice.volume[1] = voice.volume[2] = voice.volume[3] = 0;
            break;
        default:
            break;
    }
}

std::int32_t NamcoWsgDeviceAdapter::WaveformSample(std::uint8_t select, std::uint32_t counter) const {
    const std::uint32_t position = (counter >> fracBits_) & 0x1F;
    const std::uint32_t pos = (static_cast<std::uint32_t>(select) << 5) + position;
    return static_cast<std::int32_t>(waveRom_[pos & 0xFF] & 0x0F) - 8;
}

std::size_t NamcoWsgDeviceAdapter::Render(std::uint64_t inputClocks, std::vector<std::vector<float>>& voiceSamples) {
    voiceSamples.resize(voiceCount_);
    const std::uint64_t samples = inputClocks * outputSamplesPerClock_;
    for (std::uint32_t v = 0; v < voiceCount_; ++v) {
        Voice& voice = voices_[v];
        std::vector<float>& out = voiceSamples[v];
        bool audible = soundEnable_;
        if (audible) {
            if (type_ == Type::PolePos) {
                audible = voice.volume[0] || voice.volume[1] || voice.volume[2] || voice.volume[3];
            } else {
                audible = voice.volume[0] != 0;
            }
        }
        if (!audible) {
            out.insert(out.end(), static_cast<std::size_t>(samples), 0.0f);
            continue;
        }
        for (std::uint64_t i = 0; i < samples; ++i) {
            out.push_back(static_cast<float>(WaveformSample(voice.waveformSelect, voice.counter)) / 8.0f);
            voice.counter += voice.frequency;
        }
    }
    return static_cast<std::size_t>(samples);
}
