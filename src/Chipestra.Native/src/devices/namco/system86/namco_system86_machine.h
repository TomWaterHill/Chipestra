// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/hd63701/mame_derived_hd63701_adapter.h"
#include "devices/sound/cus30/cus30_device_adapter.h"
#include "devices/sound/ym2151/ym2151_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// The sound hardware of the Namco System 86 boards (Genpei Toma Den, Rolling Thunder): one HD63701V0 (CUS60) that runs
// the sound program from its internal ROM and a 32 KB sub-program ROM, a YM2151, a CUS30, and a sample player (a
// second HD63701 programmed as a player; its samples are 8 bit, in blocks of 64 KB with an offset table at the start of
// each block). The main CPU is not emulated: SendCommand() writes the request flag the game's main CPU would write into
// the CUS30's shared RAM for a song, or starts a sample the way the main CPU's write to the sample player does.
class NamcoSystem86Machine final : public IMachine {
public:
    enum class Board {
        GenpeiTomaDen,    // YM2151 at 0x2800
        RollingThunder,   // YM2151 at 0x2000
    };

    // 49.152MHz / 8 = 6.144MHz input; one executed cycle takes 4 input clocks.
    static constexpr ClockRate kMcuClockRate{1'536'000};
    static constexpr ClockRate kYm2151ClockRate{3'579'545};
    // 49.152MHz / 2048.
    static constexpr ClockRate kCus30ClockRate{24'000};
    // 6MHz / 1000.
    static constexpr std::uint32_t kPcmRateHz = 6000;
    // Vblank, 192000 / 60.606... ticks.
    static constexpr std::uint64_t kVblankPeriodTicks = 3168;

    // The request table inside the CUS30 shared RAM (MCU address 0x1000 + offset): one byte per sound number n at
    // kRequestTableOffset + n; the MCU's driver plays n when it finds 1 there.
    static constexpr std::uint16_t kRequestTableOffset = 0x280;
    static constexpr std::uint16_t kRequestTableSize = 0x80;
    static constexpr std::uint32_t kMaxRequestNumber = 0x7F;
    // MusicCommand::Auxiliary bit (<track repeat="true">): the request flag is written again at every vblank.
    static constexpr std::uint8_t kRepeatRequestBit = 0x20;
    static constexpr std::uint8_t kControlTrackBit = 0x80;

    static constexpr std::size_t kInternalRomSize = 0x1000;
    static constexpr std::size_t kSubRomSize = 0x8000;
    static constexpr std::size_t kPcmRomSize = 0x80000;
    static constexpr std::uint32_t kPcmVoiceCount = 2;

    static constexpr std::uint64_t kBootWarmupFrames = 192'000ull;  // 1.0 s
    static constexpr std::uint64_t kBlockFrames = 256;

    // The route gains of the MAME driver are YM2151 (right channel only) 0.60, CUS30 0.50 and sample player 1.0. The
    // values below keep those ratios (the YM2151 of the Dragon Spirit board at route 0.50 being 1.0) and are scaled so
    // that the output level of a song equals the level of MAME's recording of the same song (the root-mean-square level
    // of one output channel against the mono recording, 1.00 over the windows of two songs).
    static constexpr float kYm2151RoutingGain = 1.20f;
    static constexpr float kCus30RoutingGain = 0.058f;
    static constexpr float kPcmRoutingGain = 2.0f;

    NamcoSystem86Machine(Board board, std::vector<std::uint8_t> internal_rom, std::vector<std::uint8_t> sub_rom,
                         std::vector<std::uint8_t> pcm_rom);
    ~NamcoSystem86Machine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test-only observation points.
    MameDerivedHd63701Adapter& McuForTest() { return *mcu_; }
    Ym2151DeviceAdapter& Ym2151ForTest() { return *ym2151_; }
    Cus30DeviceAdapter& Cus30ForTest() { return *cus30_; }
    std::uint64_t McuCyclesForTest() const { return mcu_cycles_done_; }
    // Called for every MCU write to the YM2151 / CUS30: (is_ym2151, offset, value, MCU cycle).
    using WriteObserver = std::function<void(bool, std::uint16_t, std::uint8_t, std::uint64_t)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }

private:
    struct PcmVoice {
        std::uint8_t select = 0;
        bool playing = false;
        std::uint32_t base = 0;
        std::uint32_t position = 0;
        int volume = 0;
        int silence = 0;
    };

    std::uint8_t McuRead(std::uint16_t address);
    void McuWrite(std::uint16_t address, std::uint8_t value);
    std::uint64_t McuNowCycles() const;
    void SyncCus30(std::uint64_t samples);
    void SyncYm2151(std::uint64_t clocks);
    void SyncPcm(std::uint64_t samples);
    void SyncAllToMcu();
    void RunMcuTo(std::uint64_t targetCycles);
    void UpdateChannelRouting();
    void StartPcm(std::uint32_t voice, std::uint8_t select, std::uint8_t data);
    void RunBootWarmup();
    void ResetState();

    static constexpr std::uint32_t kYm2151Base = 0;
    static constexpr std::uint32_t kCus30Base = kYm2151Base + Ym2151DeviceAdapter::kChannelCount;
    static constexpr std::uint32_t kPcmBase = kCus30Base + Cus30DeviceAdapter::kVoiceCount;

    Board board_;
    std::uint16_t ym2151_base_;
    std::vector<std::uint8_t> internal_rom_;
    std::vector<std::uint8_t> sub_rom_;
    std::vector<std::uint8_t> pcm_rom_;
    std::array<std::uint8_t, 0xC00> ram_{};

    DeviceManager device_manager_;
    MameDerivedHd63701Adapter* mcu_ = nullptr;
    Cus30DeviceAdapter* cus30_ = nullptr;
    Ym2151DeviceAdapter* ym2151_ = nullptr;
    ClockConverter mcu_clock_converter_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t mcu_cycles_done_ = 0;
    std::uint64_t cus30_samples_done_ = 0;
    std::uint64_t cus30_block_end_samples_ = 0;
    std::uint64_t ym2151_clocks_done_ = 0;
    std::uint64_t ym2151_block_end_clocks_ = 0;
    std::uint64_t pcm_samples_done_ = 0;
    std::uint64_t vblank_pulses_ = 0;
    bool command_sent_since_reset_ = false;
    int repeated_request_ = -1;

    std::array<PcmVoice, kPcmVoiceCount> pcm_{};
    std::vector<std::vector<float>> cus30_scratch_;
    std::vector<std::vector<float>> ym2151_scratch_;
    std::array<std::vector<float>, kPcmVoiceCount> pcm_scratch_;
    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    WriteObserver write_observer_;
};
