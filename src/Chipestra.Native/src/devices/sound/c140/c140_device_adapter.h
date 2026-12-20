// license:BSD-3-Clause
// copyright-holders:R. Belmont
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/c140.cpp, c140.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#pragma once

#include "device_manager.h"

#include <array>
#include <cstdint>
#include <vector>

// Port of MAME's c140_device / c219_device (see THIRD-PARTY-NOTICES.md): a 24-voice (C140) or 16-voice (C219 ASIC)
// PCM chip. A voice plays 8-bit compressed or 12-bit linear signed samples (C140), or 8-bit linear or compressed samples
// (C219) from an external ROM, with a per-voice pitch, loop and left/right volumes.
//
// The sample ROM is given as 16-bit words in the arrangement of MAME's "c140" region (a C140 word is addressed in units
// of 16 bits; see ReadRomWord). Stereo is expressed as routing: Render() outputs one mono, volume-independent
// sample per voice, and the owning Machine derives LogicalChannel::Pan / RoutingGain from the voice volumes.
class C140DeviceAdapter final : public IDevice {
public:
    enum class Type { C140, C219 };

    static constexpr std::uint32_t kMaxVoices = 24;

    // `clockHz` is the chip clock (it is also the output sample rate). The C140 has a 24-bit sample address.
    C140DeviceAdapter(Type type, std::uint32_t clockHz);

    // The sample ROM. The C140's words are read through the voice ROM wiring of Namco System 2/21 (the three voice
    // ROMs: an 8-bit high byte from one of two ROMs, a 4-bit nibble from a third); the C219 reads 8-bit bytes.
    void SetRom(std::vector<std::uint16_t> words) { rom_ = std::move(words); }
    // How the board wires the sample ROMs to the chip's address: System 2 selects voice ROMs by address bits, System 21 reads
    // a plain 4 MB image with two address bits folded.
    enum class RomLayout { Namcos2, Namcos21 };
    void SetRomLayout(RomLayout layout) { rom_layout_ = layout; }
    void SetExternalBytes(const std::uint8_t* data, std::size_t size) { external_bytes_ = data; external_size_ = size; }

    void Reset();

    std::uint8_t Read8(std::uint16_t offset);
    void Write8(std::uint16_t offset, std::uint8_t value);

    // Advances every voice by `samples` output samples and appends each voice's mono (volume-independent) float sample to
    // `voiceSamples[voice]`. Returns the number of samples appended per voice.
    std::size_t Render(std::uint64_t samples, std::vector<std::vector<float>>& voiceSamples);

    // The INT1 timer counts the chip's own clock: AdvanceTimer() takes the number of chip clocks that have passed.
    void AdvanceTimer(std::uint64_t clocks);
    // True while the INT1 line is asserted (to the sound CPU's FIRQ).
    bool Int1Asserted() const { return int1_asserted_; }

    std::uint32_t VoiceCount() const { return type_ == Type::C219 ? 16u : 24u; }
    // Volumes after the chip's own scaling (the value Render()'s mono sample is multiplied by to get one speaker's level).
    std::uint32_t VoiceVolumeLeft(std::uint32_t voice) const;
    std::uint32_t VoiceVolumeRight(std::uint32_t voice) const;
    bool VoiceKeyedOn(std::uint32_t voice) const { return voices_[voice].key != 0; }

private:
    struct Voice {
        std::int32_t ptoffset = 0;
        std::int32_t pos = 0;
        std::int32_t key = 0;
        std::int32_t lastdt = 0;
        std::int32_t prevdt = 0;
        std::int32_t dltdt = 0;
        std::int32_t bank = 0;
        std::int32_t mode = 0;
        std::int32_t sample_start = 0;
        std::int32_t sample_end = 0;
        std::int32_t sample_loop = 0;
    };

    std::uint16_t ReadRomWord(std::uint32_t wordAddress) const;
    std::uint8_t ReadRomByte(std::uint32_t byteAddress) const;
    std::int32_t FindSample(std::int32_t address, std::int32_t bank, std::uint32_t voice) const;
    std::uint8_t KeyOnStatus(std::uint16_t offset) const;
    bool Looped(const Voice& v) const { return ((v.mode >> 4) & 1) != 0; }
    bool Mulaw(const Voice& v) const { return type_ == Type::C219 ? (v.mode & 1) != 0 : ((v.mode >> 3) & 1) != 0; }
    bool Noise(const Voice& v) const { return ((v.mode >> 2) & 1) != 0; }
    bool InvertLeftOut(const Voice& v) const { return ((v.mode >> 3) & 1) != 0; }
    bool InvertSign(const Voice& v) const { return ((v.mode >> 6) & 1) != 0; }

    Type type_;
    std::uint32_t clock_;
    std::vector<std::uint16_t> rom_;
    const std::uint8_t* external_bytes_ = nullptr;
    std::size_t external_size_ = 0;
    RomLayout rom_layout_ = RomLayout::Namcos2;
    std::array<std::uint8_t, 0x200> reg_{};
    std::array<std::int16_t, 256> pcmtbl_{};
    std::array<Voice, kMaxVoices> voices_{};
    std::uint16_t lfsr_ = 0x1234;

    bool timer_active_ = false;
    std::uint64_t timer_remaining_ = 0;  // chip clocks until INT1 asserts
    bool int1_asserted_ = false;
};
