// license:BSD-3-Clause
// copyright-holders:Hiromitsu Shioya, Olivier Galibert
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/segapcm.cpp
//   src/devices/sound/segapcm.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#pragma once

#include "address_space.h"
#include "clock.h"
#include "device_manager.h"

#include <cstdint>
#include <vector>

// Port of MAME's segapcm_discrete_device: the 8-voice SegaPCM of the Space Harrier
// style sound board (a discrete-parts version of the 16-voice 315-5218 that
// SegaPcmDeviceAdapter models). The voice tick logic is the same as the
// 315-5218's; what differs is the register layout (voice number in bits 3-5,
// voice registers at 0x42-0x47 and 0xC4-0xC6), the voice count, the output
// rate (clock / 64) and the absence of sample-ROM banking: the sample ROM is
// addressed directly by the 16-bit sample address.
//
// Deterministic time model: never reads a wall clock. Playback advances a
// chip-clock counter only inside Render(); one output sample is
// kOutputClockDivider chip clocks (one voice tick per voice).
//
// Implements IDevice so a Machine's DeviceManager owns it, and
// AddressSpaceEndpoint so a Machine's memory map can map its register window
// directly (the sound Z80 sees it at memory 0xE000-0xE0FF, mirror 0x0F00).
class SegaPcmDiscreteDeviceAdapter final : public IDevice, public AddressSpaceEndpoint {
public:
    static constexpr std::uint32_t kVoiceCount = 8;

    // Chip input clock: the sound board's 8MHz crystal / 2.
    static constexpr ClockRate kMasterClockRate{4'000'000};
    // MAME's CLOCK_DIVIDER = MaxVoices * 8.
    static constexpr std::uint32_t kOutputClockDivider = kVoiceCount * 8;
    static constexpr std::uint32_t kOutputSampleRateHz = 4'000'000u / kOutputClockDivider;  // 62500

    // `sampleRom` is the PCM sample data (copied in).
    explicit SegaPcmDiscreteDeviceAdapter(std::vector<std::uint8_t> sampleRom);

    SegaPcmDiscreteDeviceAdapter(const SegaPcmDiscreteDeviceAdapter&) = delete;
    SegaPcmDiscreteDeviceAdapter& operator=(const SegaPcmDiscreteDeviceAdapter&) = delete;

    // Power-on-equivalent reset: register RAM and all voice registers back to
    // 0xFF / disabled, playback position cleared.
    void Reset();

    // `offset` is 0x00-0xFF; voice index = bits 3-5, register = offset & 0xC7.
    void WriteRegister(std::uint8_t offset, std::uint8_t value);
    std::uint8_t ReadRegister(std::uint8_t offset) const;

    // AddressSpaceEndpoint: only the low 8 bits of `offset` select a register.
    std::uint8_t Read8(std::uint64_t offset) const override;
    void Write8(std::uint64_t offset, std::uint8_t value) override;

    // Advances the chip by `masterClocks` chip clocks and appends each voice's
    // mono float sample to `voiceSamples` (a kVoiceCount-long vector of
    // buffers). The sample is the voice's raw waveform normalized to [-1, 1],
    // WITHOUT the per-voice left/right volume applied; the owning Machine reads
    // VoiceVolumeLeft/Right() and folds the balance into the LogicalChannel's
    // pan and routing gain. Partial samples carry to the next call. Returns
    // the number of output samples appended to each buffer.
    std::size_t Render(std::uint64_t masterClocks, std::vector<std::vector<float>>& voiceSamples);

    // Per-voice 7-bit left / right output volumes (registers 0x42 / 0x43).
    std::uint8_t VoiceVolumeLeft(std::uint32_t voice) const;
    std::uint8_t VoiceVolumeRight(std::uint32_t voice) const;

    std::uint64_t GeneratedSampleCount() const;

private:
    struct Voice {
        std::uint32_t addr = 0xFFFFFFFFu;  // 16.8 fixed point
        std::uint16_t loop = 0xFFFFu;
        std::uint8_t end = 0xFFu;
        std::uint8_t freq = 0xFFu;
        std::uint8_t lvol = 0xFFu;
        std::uint8_t rvol = 0xFFu;
        std::uint8_t ctrl = 0xFFu;  // bit0 set = disabled (power-on state)
    };

    void TickVoice(Voice& voice, std::int32_t& lout, std::int32_t& rout) const;
    std::uint8_t ReadSample(std::uint32_t byteAddr) const;

    std::vector<std::uint8_t> sample_rom_;
    Voice voices_[kVoiceCount];
    std::uint8_t register_ram_[256];
    std::uint64_t partial_master_clocks_ = 0;
    std::uint64_t generated_samples_ = 0;
};
