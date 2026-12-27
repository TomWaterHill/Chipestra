// license:BSD-3-Clause
// copyright-holders:Steven Frew, Phil Stroffolino, Paul Leaman
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/bionicc.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sound/ym2151/ym2151_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// The sound side of Capcom's Bionic Commando board: a Z80 and a YM2151. The main CPU and the protection MCU that
// carries the commands to the Z80 are not emulated.
//
//   0x0000-0x7FFF  ROM
//   0x8000-0x8001  YM2151
//   0xA000         the byte from the MCU (0xFF: no command); writes go back to the MCU and are ignored
//   0xC000-0xC7FF  RAM
//
// The main CPU raises the Z80's NMI once a video frame; a command takes the place of the idle value for one of them.
//
// Switching songs (and the Music Stop track, command 0xFF) starts again from a full Reset().
//
// LogicalChannels: YM2151 FM 1-8 (ids 0-7).
class BionicCommandoMachine final : public IMachine {
public:
    static constexpr ClockRate kZ80ClockRate{3'579'545};  // also the YM2151's clock

    // The video frame: 6MHz pixel clock, 384 x 260 pixels (about 60.1Hz).
    static constexpr std::uint64_t kPixelsPerFrame = 384ull * 260;
    static constexpr std::uint64_t kPixelClockHz = 6'000'000;

    static constexpr std::uint64_t kWarmupChunkTicks = 256;
    static constexpr std::uint64_t kBootWarmupTicks = 256ull * 768;

    static constexpr std::uint8_t kIdleLatchValue = 0xFF;
    // Each YM2151 output to the mono speaker.
    static constexpr float kYm2151RouteGain = 0.60f;
    static constexpr std::size_t kSoundRomSize = 0x8000;
    static constexpr std::uint32_t kChannelCount = Ym2151DeviceAdapter::kChannelCount;

    explicit BionicCommandoMachine(std::vector<std::uint8_t> sound_rom);
    ~BionicCommandoMachine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t) override {}

    // Test-only observation points.
    std::uint8_t ReadMemoryForTest(std::uint16_t address) { return Read(address); }
    // Sets the MCU's byte and raises the NMI, as the original does once a frame; the machine's own frame timer is off
    // from then on.
    void FrameForTest(std::uint8_t value) {
        latch_ = value;
        driven_by_test_ = true;
        Nmi();
    }
    // Every write to the YM2151 (register, value), with the Z80's cycle.
    using WriteObserver = std::function<void(std::uint64_t cycle, std::uint8_t reg, std::uint8_t value)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }

private:
    void ResetState();
    void RunWarmup();
    std::uint8_t Read(std::uint16_t address);
    void Write(std::uint16_t address, std::uint8_t value);
    void Nmi();
    std::uint64_t CurrentCycle() const;
    void SyncSound(std::uint64_t cpu_cycle_mark);
    void RunCpuUpToTicks(std::uint64_t absoluteTicks);
    void UpdateChannelRouting();

    std::vector<std::uint8_t> sound_rom_;
    std::array<std::uint8_t, 0x800> ram_{};

    DeviceManager device_manager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    Ym2151DeviceAdapter* ym2151_ = nullptr;

    ClockConverter clock_converter_;  // canonical ticks -> Z80 / YM2151 cycles

    std::uint8_t latch_ = kIdleLatchValue;
    std::uint8_t ym_address_ = 0;
    std::uint8_t pending_command_ = 0;
    bool pending_command_valid_ = false;
    bool command_sent_since_reset_ = false;
    bool driven_by_test_ = false;
    std::uint64_t cumulative_ticks_processed_ = 0;
    std::uint64_t cpu_cycles_executed_ = 0;
    std::uint64_t sound_sync_cycle_ = 0;
    std::uint64_t frames_delivered_ = 0;

    WriteObserver write_observer_;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> ym2151_scratch_;
};
