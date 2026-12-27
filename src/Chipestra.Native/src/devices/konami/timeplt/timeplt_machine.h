// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/shared/timeplt_a.cpp, src/mame/konami/timeplt.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sound/ay8910/ay8910_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// The sound board of Konami's Time Pilot: a Z80 and two AY-3-8910, each of whose six channels has its own switchable
// RC low-pass filter. The main CPU is not emulated; it writes a command latch and pulses the Z80's interrupt.
//
//   0x0000-0x2FFF  ROM
//   0x3000-0x33FF  RAM (mirrored up to 0x3FFF)
//   0x4000         AY #1 data            0x5000  AY #1 register number
//   0x6000         AY #2 data            0x7000  AY #2 register number
//   0x8000-0xFFFF  a write sets the filters from the address bits
//
// AY #1 port A reads the command latch, port B a counter of the Z80's clock.
//
// Switching songs (and the Music Stop track) starts again from a full Reset().
//
// LogicalChannels: AY #1 channels A-C (ids 0-2), AY #2 channels A-C (ids 3-5).
class TimePilotMachine final : public IMachine {
public:
    static constexpr ClockRate kZ80ClockRate{1'789'772};
    static constexpr ClockRate kAyClockRate{1'789'772};
    static constexpr std::size_t kSoundRomSize = 0x3000;
    // Each AY channel to the mono speaker.
    static constexpr float kAyRouteGain = 0.60f;

    // Time given to the Z80 to boot before the first command.
    static constexpr std::uint64_t kWarmupChunkTicks = 256;
    static constexpr std::uint64_t kBootWarmupTicks = 256ull * 768;

    // The Music Stop track's command: the board only starts again.
    static constexpr std::uint8_t kStopCommand = 0xFF;
    static constexpr std::uint32_t kChipCount = 2;
    static constexpr std::uint32_t kChannelCount = kChipCount * Ay8910DeviceAdapter::kChannelCount;

    explicit TimePilotMachine(std::vector<std::uint8_t> sound_rom);
    ~TimePilotMachine() override;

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
    void WriteMemoryForTest(std::uint16_t address, std::uint8_t value) { Write(address, value); }
    // Writes the command latch and interrupts the Z80, as the main CPU does.
    void LatchForTest(std::uint8_t value) { latch_ = value; }
    void InterruptForTest() { cpu_->AssertIrqHoldLine(); }
    // Every write to the AY chips (chip 0 or 1, register, value), with the Z80's cycle.
    using WriteObserver = std::function<void(std::uint64_t cycle, int chip, std::uint8_t reg, std::uint8_t value)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }

private:
    void ResetState();
    void RunWarmup();
    std::uint8_t Read(std::uint16_t address);
    void Write(std::uint16_t address, std::uint8_t value);
    std::uint64_t CurrentCycle() const;
    void SyncSound(std::uint64_t cpu_cycle_mark);
    void RunCpuUpToTicks(std::uint64_t absoluteTicks);
    void SetFilters(std::uint16_t offset);

    std::array<std::array<float, 3>, 2> filter_k_{};       // per chip and channel: 1 passes the signal unchanged
    std::array<std::array<float, 3>, 2> filter_memory_{};
    std::uint8_t latch_ = 0;

    std::vector<std::uint8_t> sound_rom_;
    std::array<std::uint8_t, 0x400> ram_{};

    DeviceManager device_manager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    std::array<Ay8910DeviceAdapter*, kChipCount> ay_{};

    ClockConverter clock_converter_;  // canonical ticks -> Z80 cycles

    std::array<std::uint8_t, kChipCount> ay_address_{};
    bool command_sent_since_reset_ = false;
    std::uint64_t cumulative_ticks_processed_ = 0;
    std::uint64_t cpu_cycles_executed_ = 0;
    std::uint64_t sound_sync_cycle_ = 0;  // the Z80 cycle up to which the AY chips have been rendered

    WriteObserver write_observer_;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::array<std::vector<std::vector<float>>, kChipCount> ay_scratch_;
};
