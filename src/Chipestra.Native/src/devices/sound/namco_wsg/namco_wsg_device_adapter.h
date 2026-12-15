// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria,Aaron Giles
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/namco.cpp
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#pragma once

#include "device_manager.h"

#include <array>
#include <cstdint>
#include <vector>

// Port of MAME's namco_wsg_device (PROM based 3-voice design: Pac-Man, Rally-X, Dig Dug, Xevious, ...),
// namco_15xx_device (8 voices, custom 15XX: Mappy, Grobda, Gaplus, Toypop, ...) and polepos_wsg_device (8 voices,
// four outputs: Pole Position). The waveform data is a 256 byte PROM (eight waveforms of 32 four-bit samples) that the
// Machine supplies.
//
// Like MAME, the chip is rendered at an internal rate of at least 192kHz: the clock is doubled until it gets there and
// Render() makes (1 << doublings) samples per input clock. A voice whose volume is 0 stands still. Every voice gives one
// mono, volume-independent waveform sample (silent when the volume is 0); the owning Machine derives the voice's gain
// from VoiceVolume().
class NamcoWsgDeviceAdapter final : public IDevice {
public:
    enum class Type {
        Wsg3,       // 3 voices, registers 0x00-0x1F, 4-bit writes
        Namco15xx,  // 8 voices, registers 0x00-0x3F
        PolePos,    // 8 voices, registers 0x00-0x3F, four outputs per voice
    };

    static constexpr std::size_t kWaveRomSize = 0x100;
    static constexpr std::uint32_t kMaxVoices = 8;

    NamcoWsgDeviceAdapter(Type type, std::vector<std::uint8_t> waveRom);

    // Power-on state (the chips have no reset line): registers, counters and the sound enable (on) are cleared.
    void Reset();

    // `clockHz` is the chip's input clock (MAME's device clock); it decides the internal rate and the fractional bits.
    void Configure(std::uint32_t clockHz);

    std::uint32_t VoiceCount() const { return voiceCount_; }
    // Output samples Render() makes per input clock.
    std::uint32_t OutputSamplesPerClock() const { return outputSamplesPerClock_; }

    // Register access as the board's CPU does it (offset within the chip's register window).
    void WriteRegister(std::uint16_t offset, std::uint8_t value);
    std::uint8_t ReadRegister(std::uint16_t offset) const;
    void SetSoundEnable(bool enabled) { soundEnable_ = enabled; }
    bool SoundEnable() const { return soundEnable_; }

    // Advances every voice by `inputClocks` input clocks; appends VoiceCount() * ... samples (OutputSamplesPerClock() per
    // clock) to voiceSamples[voice]. Returns the number of samples appended per voice.
    std::size_t Render(std::uint64_t inputClocks, std::vector<std::vector<float>>& voiceSamples);

    // 4-bit volume of a voice for output 0..3 (output 0 only, except for PolePos: front left, front right, rear left,
    // rear right).
    std::uint8_t VoiceVolume(std::uint32_t voice, std::uint32_t output = 0) const { return voices_[voice].volume[output]; }

    // Test-only observation points.
    std::uint32_t FrequencyForTest(std::uint32_t voice) const { return voices_[voice].frequency; }
    std::uint32_t CounterForTest(std::uint32_t voice) const { return voices_[voice].counter; }
    std::uint8_t WaveformSelectForTest(std::uint32_t voice) const { return voices_[voice].waveformSelect; }

private:
    struct Voice {
        std::uint32_t frequency = 0;
        std::uint32_t counter = 0;
        std::uint8_t volume[4] = {0, 0, 0, 0};
        std::uint8_t waveformSelect = 0;
    };

    std::int32_t WaveformSample(std::uint8_t select, std::uint32_t counter) const;

    Type type_;
    std::uint32_t voiceCount_;
    std::array<std::uint8_t, kWaveRomSize> waveRom_{};
    std::array<std::uint8_t, 0x40> registers_{};
    std::array<Voice, kMaxVoices> voices_{};
    bool soundEnable_ = true;
    std::uint32_t outputSamplesPerClock_ = 8;
    int fracBits_ = 18;
};
