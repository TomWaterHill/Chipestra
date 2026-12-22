// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "mame_route.h"
#include "devices/cpu/hd63701/mame_derived_hd63701_adapter.h"
#include "devices/sound/cus30/cus30_device_adapter.h"

#include <array>
#include <functional>
#include <cstdint>
#include <memory>
#include <vector>

// The sound hardware of the Namco boards whose sound is one HD63701V0 (CUS60) driving one CUS30: Pac-Land,
// the Sky Kid board (Dragon Buster) and the Baraduke board (Metro-Cross). The MCU runs a program from its
// internal ROM and a sub-program ROM, writes the waveforms and the voice registers of the CUS30 itself and reads
// the sound requests the main CPU leaves in the CUS30's shared RAM. The main CPU is not emulated:
// SendCommand() writes the request flag the game's main CPU would write (see kRequestTableOffset).
//
// Only the interrupt wiring differs between the boards (see Board).
class NamcoCus60Machine final : public IMachine {
public:
    enum class Board {
        PacLand,   // IRQ at vblank while enabled; a write to 0x4000-0x5FFF enables, 0x6000-0x7FFF disables
        SkyKid,    // the same wiring as Pac-Land
        Baraduke,  // IRQ at vblank, held until the MCU takes it
    };

    // 49.152MHz / 8 = 6.144MHz input; one executed cycle takes 4 input clocks.
    static constexpr ClockRate kMcuClockRate{1'536'000};
    // 49.152MHz / 2048.
    static constexpr ClockRate kCus30ClockRate{24'000};
    // Vblank, 192000 / 60.606... ticks.
    static constexpr std::uint64_t kVblankPeriodTicks = 3168;

    // The sound request table inside the CUS30 shared RAM (MCU address 0x1000 + offset): two bytes per sound
    // number n at kRequestTableOffset + n; the MCU's driver plays n when it finds 1 in the first byte.
    static constexpr std::uint16_t kRequestTableOffset = 0x280;
    static constexpr std::uint16_t kRequestTableSize = 0x80;
    static constexpr std::uint32_t kMaxRequestNumber = 0x7F;
    // MusicCommand::Auxiliary bit (<track repeat="true">): the request flag is written again at every vblank, as the
    // game's main CPU does while its music plays. The sound program clears the flag when the song has played through,
    // so the song starts over.
    static constexpr std::uint8_t kRepeatRequestBit = 0x20;
    // Auxiliary bit 7 marks a control track (the Music Stop).
    static constexpr std::uint8_t kControlTrackBit = 0x80;

    static constexpr std::size_t kInternalRomSize = 0x1000;
    static constexpr std::size_t kSubRomSize = 0x2000;

    static constexpr std::uint64_t kBootWarmupFrames = 192'000ull;  // 1.0 s
    static constexpr std::uint64_t kBlockFrames = 256;

    // Output gain of one voice at full volume: the MAME drivers of these boards route the chip to a mono speaker at 1.0,
    // so each speaker receives the voice at 1.0 times MAME's own scale.
    static constexpr float kCus30RoutingGain =
        mame_route::FromRoute({1.0f, mame_route::Speaker::Both}, mame_route::kNamco8VoiceScale).gain;

    NamcoCus60Machine(Board board, std::vector<std::uint8_t> internal_rom, std::vector<std::uint8_t> sub_rom);
    ~NamcoCus60Machine() override;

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
    Cus30DeviceAdapter& Cus30ForTest() { return *cus30_; }
    std::uint8_t ReadMcuMemory(std::uint16_t address) { return McuRead(address); }
    // Back to the power-on state with no start-up run: the MCU is at its reset vector, as when the main CPU releases its reset line.
    void PowerOnWithoutWarmupForTest() { ResetState(); channels_registered_ = false; }
    // Tick of the first vblank after the MCU starts (default: one period). The main board's frame timing decides it.
    void SetFirstVblankTickForTest(std::uint64_t tick) { first_vblank_tick_ = tick; }
    // The MCU's own time in seconds, including the instruction being executed.
    double McuSecondsForTest() { return static_cast<double>(mcu_cycles_done_ + mcu_->CyclesConsumedThisCall()) / static_cast<double>(kMcuClockRate.hz); }
    // Called for every MCU access to the CUS30 window: (is_write, offset in the window, value).
    using Cus30AccessObserver = std::function<void(bool, std::uint16_t, std::uint8_t)>;
    void SetCus30AccessObserverForTest(Cus30AccessObserver observer) { cus30_access_observer_ = std::move(observer); }
    void SetRamAccessObserverForTest(Cus30AccessObserver observer) { ram_access_observer_ = std::move(observer); }
    void SetPacLandInputByteForTest(unsigned index, std::uint8_t value) { pacland_input_[index & 3] = value; }

private:
    std::uint8_t McuRead(std::uint16_t address);
    void McuWrite(std::uint16_t address, std::uint8_t value);
    // Renders the CUS30 up to `samples` (cumulative since Initialize()/Reset()).
    void SyncCus30(std::uint64_t samples);
    void RunMcuTo(std::uint64_t targetCycles);
    void UpdateChannelStereoRouting();
    void RunBootWarmup();
    void ResetState();

    Board board_;
    std::vector<std::uint8_t> internal_rom_;
    std::vector<std::uint8_t> sub_rom_;
    std::array<std::uint8_t, 0x800> ram_{};

    DeviceManager device_manager_;
    MameDerivedHd63701Adapter* mcu_ = nullptr;
    Cus30DeviceAdapter* cus30_ = nullptr;
    ClockConverter mcu_clock_converter_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t mcu_cycles_done_ = 0;
    std::uint64_t cus30_samples_done_ = 0;
    std::uint64_t cus30_block_end_samples_ = 0;
    std::uint64_t vblank_pulses_ = 0;
    std::uint64_t first_vblank_tick_ = kVblankPeriodTicks;
    bool irq_enabled_ = false;
    bool command_sent_since_reset_ = false;
    int repeated_request_ = -1;  // the request number written again at every vblank, or -1
    std::uint8_t input_port_select_ = 0xFF;  // the input row the MCU selected through port 1

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> cus30_scratch_;
    Cus30AccessObserver cus30_access_observer_;
    Cus30AccessObserver ram_access_observer_;
    std::uint8_t pacland_input_[4] = {0xFF, 0xFF, 0xFF, 0xFF};
};
