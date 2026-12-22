// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "mame_route.h"
#include "devices/cpu/hd63701/mame_derived_hd63701_adapter.h"
#include "devices/cpu/m6502/mame_derived_r65c02_adapter.h"
#include "devices/sound/cus30/cus30_device_adapter.h"
#include "devices/sound/dac8bitr2r/dac8bitr2r_device_adapter.h"
#include "devices/sound/ym2151/ym2151_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// The sound hardware of Namco's Thunder Ceptor / Thunder Ceptor II: an HD63701V0 (CUS60) with a 16 KB sub-program ROM that
// reads the game's requests from the CUS30's shared RAM and passes them on, through a 256-byte shared RAM, to a first R65C02
// that plays the YM2151 and starts samples, and, through a second 256-byte shared RAM, to a second R65C02 that plays the
// samples through an 8-bit DAC. The CUS30 is played by the HD63701. The main CPU is not emulated: SendCommand() writes the
// request bytes the game's main CPU writes into the CUS30's shared RAM.
class NamcoTceptorMachine final : public IMachine {
public:
    // 49.152MHz / 8 = 6.144MHz input; one executed cycle takes 4 input clocks.
    static constexpr ClockRate kMcuClockRate{1'536'000};
    // 49.152MHz / 24.
    static constexpr ClockRate kAudioCpuClockRate{2'048'000};
    // 14.318181MHz / 4.
    static constexpr ClockRate kYm2151ClockRate{3'579'545};
    // 49.152MHz / 2048.
    static constexpr ClockRate kCus30ClockRate{24'000};
    // Vblank, 192000 / 60.606... ticks.
    static constexpr std::uint64_t kVblankPeriodTicks = 3168;
    // The three CPUs take turns in slices of this many ticks (1/6000 s, the quantum of the original).
    static constexpr std::uint64_t kSliceTicks = 32;
    struct SharedSeed { std::uint16_t address; std::uint8_t value; };
    static constexpr SharedSeed kSongVolumeSeeds[3] = {{0x04, 0x59}, {0x06, 0x60}, {0x18, 0xDF}};

    // Request layout inside the CUS30's shared RAM (offsets from the start of the CUS30).
    static constexpr std::uint16_t kCommandFlagOffset = 0x3A0;   // 1 for two frames after a command
    static constexpr std::uint16_t kCommandValueOffset = 0x3A1;
    static constexpr std::uint16_t kSecondFlagOffset = 0x3A2;
    static constexpr std::uint16_t kSecondValueOffset = 0x3A3;
    static constexpr std::uint16_t kSfxTableOffset = 0x280;
    static constexpr std::uint16_t kSfxTableSize = 0x20;
    static constexpr std::uint8_t kRepeatRequestBit = 0x20;
    static constexpr std::uint8_t kControlTrackBit = 0x80;

    static constexpr std::size_t kInternalRomSize = 0x1000;
    static constexpr std::size_t kSubRomSize = 0x4000;
    static constexpr std::size_t kAudioRomSize = 0x8000;

    // The second audio CPU plays the start-up sound the game requests after power-on; it ends 1.5 s after the reset, so the
    // warm-up runs past it and no song starts over it.
    static constexpr std::uint64_t kBootWarmupFrames = 307'200ull;  // 1.6 s
    static constexpr std::uint64_t kBlockFrames = 256;

    // The route gains of the MAME driver are YM2151 1.0 (left output to the left speaker, right to the right), CUS30 0.40 (the
    // same, with a volume of its own for each side) and DAC 0.40 (to both speakers). The YM2151 and the DAC are mono per
    // channel and reach both speakers, so each gets twice its route gain (the mixer's centre pan halves a channel's gain).
    static constexpr float kYm2151RoutingGain = mame_route::FromRoute({1.0f, mame_route::Speaker::Both}, 1.0f).gain;
    static constexpr float kCus30Route = 0.40f;
    static constexpr float kCus30RoutingGain =
        mame_route::FromStereoRoutes(kCus30Route, kCus30Route, mame_route::kNamco8VoiceScale, 1.0f, 1.0f).gain;
    static constexpr float kDacRoutingGain = mame_route::FromRoute({0.40f, mame_route::Speaker::Both}, 1.0f).gain;

    NamcoTceptorMachine(std::vector<std::uint8_t> internal_rom, std::vector<std::uint8_t> sub_rom, std::vector<std::uint8_t> audio1_rom,
                        std::vector<std::uint8_t> audio2_rom);
    ~NamcoTceptorMachine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test-only observation points. Called for every write of the first audio CPU to the YM2151 / of the HD63701 to the
    // CUS30 registers: (is_ym2151, offset, value, cycle of the writing CPU).
    using WriteObserver = std::function<void(bool, std::uint16_t, std::uint8_t, std::uint64_t)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }
    // Called for every write of the HD63701 into its 0x2000 shared RAM: (offset, value, MCU cycle).
    using SharedWriteObserver = std::function<void(std::uint16_t, std::uint8_t, std::uint64_t)>;
    void SetSharedWriteObserverForTest(SharedWriteObserver observer) { shared_write_observer_ = std::move(observer); }
    // Called for every write of the second audio CPU to the DAC: (value, cycle of the writing CPU).
    using DacObserver = std::function<void(std::uint8_t, std::uint64_t)>;
    void SetDacObserverForTest(DacObserver observer) { dac_observer_ = std::move(observer); }
    std::uint64_t AudioACyclesForTest() const { return audio_a_cycles_done_; }
    const std::array<std::uint8_t, 256>& SharedRamForTest() const { return sound_shared_; }
    void SetAudioASharedWriteObserverForTest(std::function<void(std::uint16_t, std::uint8_t, std::uint64_t)> observer) { audio_a_shared_observer_ = std::move(observer); }
    void SetKeepStateForTest(bool keep) { keep_state_for_test_ = keep; }
    std::uint16_t AudioAPcForTest() const { return audio_a_->Snapshot().pc; }
    std::uint16_t AudioBPcForTest() const { return audio_b_->Snapshot().pc; }
    // Writes a CUS30 shared RAM byte at the start of the given frame (counted from power-on), as the game's main CPU would.
    void ScheduleCus30WriteForTest(std::uint64_t frame, std::uint16_t offset, std::uint8_t value) { scheduled_.push_back({frame, offset, value}); }
    void WriteCus30ForTest(std::uint16_t offset, std::uint8_t value) { cus30_->Write8(offset, value); }

private:
    std::uint8_t McuRead(std::uint16_t address);
    void McuWrite(std::uint16_t address, std::uint8_t value);
    std::uint8_t AudioARead(std::uint16_t address);
    void AudioAWrite(std::uint16_t address, std::uint8_t value);
    std::uint8_t AudioBRead(std::uint16_t address);
    void AudioBWrite(std::uint16_t address, std::uint8_t value);
    std::uint64_t McuNowCycles() const;
    std::uint64_t AudioANowCycles() const;
    std::uint64_t AudioBNowCycles() const;
    void SyncCus30ToMcu();
    void SyncYm2151ToAudioA();
    void SyncCus30(std::uint64_t samples);
    void SyncYm2151(std::uint64_t clocks);
    void RunSlice(std::uint64_t sliceEndTicks);
    void UpdateChannelRouting();
    void RunBootWarmup();
    void ResetState();
    void TickCommand();
    void BootRequests(std::uint64_t frame);

    static constexpr std::uint32_t kYm2151Base = 0;
    static constexpr std::uint32_t kCus30Base = kYm2151Base + Ym2151DeviceAdapter::kChannelCount;
    static constexpr std::uint32_t kDacBase = kCus30Base + Cus30DeviceAdapter::kVoiceCount;

    std::vector<std::uint8_t> internal_rom_;
    std::vector<std::uint8_t> sub_rom_;
    std::vector<std::uint8_t> audio1_rom_;
    std::vector<std::uint8_t> audio2_rom_;
    std::array<std::uint8_t, 0x400> mcu_ram_{};       // 0x1400-0x17FF
    std::array<std::uint8_t, 0x800> mcu_ram2_{};      // 0xC000-0xC7FF
    std::array<std::uint8_t, 0x1800> nvram_{};        // 0xC800-0xDFFF
    std::array<std::uint8_t, 0x100> mcu_shared_{};    // MCU 0x2000, first audio CPU 0x3000
    bool keep_state_for_test_ = false;
    std::function<void(std::uint16_t, std::uint8_t, std::uint64_t)> audio_a_shared_observer_;
    std::array<std::uint8_t, 0x100> sound_shared_{};  // both audio CPUs 0x0000
    std::array<std::uint8_t, 0x100> a_ram1_{};
    std::array<std::uint8_t, 0x100> a_ram2_{};
    std::array<std::uint8_t, 0x10> a_ram3_{};
    std::array<std::uint8_t, 0x100> b_ram_{};

    DeviceManager device_manager_;
    MameDerivedHd63701Adapter* mcu_ = nullptr;
    MameDerivedR65c02Adapter* audio_a_ = nullptr;
    MameDerivedR65c02Adapter* audio_b_ = nullptr;
    Cus30DeviceAdapter* cus30_ = nullptr;
    Ym2151DeviceAdapter* ym2151_ = nullptr;
    Dac8BitR2RDeviceAdapter dac_;
    ClockConverter mcu_clock_converter_;
    ClockConverter audio_clock_converter_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t mcu_cycles_done_ = 0;
    std::uint64_t audio_a_cycles_done_ = 0;
    std::uint64_t audio_b_cycles_done_ = 0;
    std::uint64_t audio_b_cycles_at_block_start_ = 0;
    std::uint64_t cus30_samples_done_ = 0;
    std::uint64_t cus30_block_end_samples_ = 0;
    std::uint64_t ym2151_clocks_done_ = 0;
    std::uint64_t ym2151_block_end_clocks_ = 0;
    std::uint64_t vblank_pulses_ = 0;
    bool mcu_irq_enabled_ = false;
    bool command_sent_since_reset_ = false;
    int command_frames_left_ = 0;
    std::uint16_t strobe_pending_ = 0;  // strobe byte (CUS30 offset) to set at the next frame
    std::uint16_t strobe_clear_ = 0;
    int repeated_request_ = -1;
    std::uint8_t repeated_value_ = 0;

    std::vector<std::vector<float>> cus30_scratch_;
    std::vector<std::vector<float>> ym2151_scratch_;
    std::vector<float> dac_scratch_;
    // One-pole DC blocker (the board's output is AC coupled): a DAC held at one value for a long time is silent.
    float dac_dc_x_ = 0.0f;
    float dac_dc_y_ = 0.0f;
    bool dac_dc_primed_ = false;
    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    WriteObserver write_observer_;
    SharedWriteObserver shared_write_observer_;
    DacObserver dac_observer_;
    struct ScheduledWrite {
        std::uint64_t frame;
        std::uint16_t offset;
        std::uint8_t value;
    };
    std::vector<ScheduledWrite> scheduled_;
};
