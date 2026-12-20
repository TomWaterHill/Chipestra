// license:BSD-3-Clause
// copyright-holders:R. Belmont, superctr
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/c352.cpp, c352.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#pragma once

#include "device_manager.h"

#include <array>
#include <cstdint>
#include <vector>

// Port of MAME's c352_device (see THIRD-PARTY-NOTICES.md): a 32-voice PCM chip with 8-bit linear or mu-law samples,
// a noise generator, loop and ping-pong playback, per-voice pitch and four ramped output volumes
// (front left/right, rear left/right). The output sample rate is the input clock divided by `divider`.
//
// The sample ROM is a flat byte image addressed by (bank << 16 | position). Stereo is expressed as routing: Render()
// outputs one mono, volume-independent sample per voice and the owning Machine derives LogicalChannel::Pan / RoutingGain
// from the voice's current output volumes.
class C352DeviceAdapter final : public IDevice {
public:
    static constexpr std::uint32_t kVoices = 32;

    C352DeviceAdapter(std::uint32_t clockHz, std::uint32_t divider);

    void SetRom(std::vector<std::uint8_t> bytes) { rom_ = std::move(bytes); }
    void Reset();

    // Register access in the chip's own 16-bit words: `offset` is the word offset (address >> 1).
    std::uint16_t Read(std::uint32_t offset) const;
    void Write(std::uint32_t offset, std::uint16_t data, std::uint16_t memMask);

    std::uint32_t SampleRate() const { return clock_ / divider_; }

    // Advances every voice by `samples` output samples and appends each voice's mono (volume-independent) float
    // sample to voiceSamples[voice]. The four output volumes ramp per sample as in the original.
    std::size_t Render(std::uint64_t samples, std::vector<std::vector<float>>& voiceSamples);

    // Current ramped output volume (0-255) of a voice: 0 front left, 1 front right, 2 rear left, 3 rear right.
    std::uint32_t VoiceVolume(std::uint32_t voice, std::uint32_t output) const { return voices_[voice].curr_vol[output]; }
    // True when the output is phase inverted: 0 front left, 1 front right, 2 rear left, 3 rear right.
    bool VoicePhaseInverted(std::uint32_t voice, std::uint32_t output) const;
    bool VoiceBusy(std::uint32_t voice) const { return (voices_[voice].flags & kFlagBusy) != 0; }

    // Diagnostic: the register file as seen by the CPU (a copy).
    std::uint16_t VoiceRegister(std::uint32_t voice, std::uint32_t index) const;

private:
    // flag bits in the voice flags register (c352.h)
    static constexpr std::uint16_t kFlagBusy = 0x8000;
    static constexpr std::uint16_t kFlagKeyOn = 0x4000;
    static constexpr std::uint16_t kFlagKeyOff = 0x2000;
    static constexpr std::uint16_t kFlagLoopHist = 0x0800;
    static constexpr std::uint16_t kFlagPhaseRl = 0x0200;
    static constexpr std::uint16_t kFlagPhaseFl = 0x0100;
    static constexpr std::uint16_t kFlagPhaseFr = 0x0080;
    static constexpr std::uint16_t kFlagLDir = 0x0040;
    static constexpr std::uint16_t kFlagLink = 0x0020;
    static constexpr std::uint16_t kFlagNoise = 0x0010;
    static constexpr std::uint16_t kFlagMulaw = 0x0008;
    static constexpr std::uint16_t kFlagFilter = 0x0004;
    static constexpr std::uint16_t kFlagLoop = 0x0002;
    static constexpr std::uint16_t kFlagReverse = 0x0001;

    struct Voice {
        std::uint32_t pos = 0;
        std::uint32_t counter = 0;
        std::int16_t sample = 0;
        std::int16_t last_sample = 0;
        std::uint16_t vol_f = 0;
        std::uint16_t vol_r = 0;
        std::uint8_t curr_vol[4] = {};
        std::uint16_t freq = 0;
        std::uint16_t flags = 0;
        std::uint16_t wave_bank = 0;
        std::uint16_t wave_start = 0;
        std::uint16_t wave_end = 0;
        std::uint16_t wave_loop = 0;
    };

    std::uint8_t RomByte(std::uint32_t address) const { return address < rom_.size() ? rom_[address] : std::uint8_t{0}; }
    void FetchSample(Voice& v);
    static void RampVolume(Voice& v, int ch, std::uint8_t val);
    static std::uint16_t RegisterValue(const Voice& v, std::uint32_t index);
    static void SetRegisterValue(Voice& v, std::uint32_t index, std::uint16_t value);

    std::uint32_t clock_;
    std::uint32_t divider_;
    std::vector<std::uint8_t> rom_;
    std::array<Voice, kVoices> voices_{};
    std::array<std::int16_t, 256> mulaw_{};
    std::uint16_t random_ = 0x1234;
    std::uint16_t control_ = 0;
};
