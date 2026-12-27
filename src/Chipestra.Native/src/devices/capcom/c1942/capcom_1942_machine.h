// license:BSD-3-Clause
// copyright-holders:Paul Leaman, Couriersud
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/1942.cpp, nl_1942.cpp); see THIRD-PARTY-NOTICES.md.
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

// The sound side of Capcom's 1942: a Z80 and two AY-3-8910. The main CPU is not emulated; on the sound side it writes
// two command latches. The Z80's interrupts come at the video scanlines the interrupt timing PROM marks.
//
//   0x0000-0x3FFF  ROM
//   0x4000-0x47FF  RAM
//   0x6000, 0x6001 command latches
//   0x8000-0x8001  AY #1 (register number, data)
//   0xC000-0xC001  AY #2
//
// A command takes the place of the idle value 0xFF in latch 0 for one video frame. Switching songs (and the Music
// Stop track) starts again from a full Reset().
//
// LogicalChannels: AY #1 channels A-C (ids 0-2), AY #2 channels A-C (ids 3-5).
class Capcom1942Machine final : public IMachine {
public:
    static constexpr ClockRate kZ80ClockRate{3'000'000};
    static constexpr ClockRate kAyClockRate{1'500'000};
    static constexpr std::size_t kSoundRomSize = 0x4000;
    static constexpr std::size_t kIrqPromSize = 0x100;
    // Gain from the AY's level to the mono speaker for the board's analog mixer (each channel over a 10k load, 220k
    // into a 2k potentiometer): the resistor values give 0.23; 0.26 matches the level of MAME's output.
    static constexpr float kAyRouteGain = 0.26f;
    static constexpr float kAyLoadOhms = 10000.0f;
    // The video frame: 6MHz pixel clock, 384 x 262 pixels.
    static constexpr std::uint64_t kPixelClockHz = 6'000'000;
    static constexpr std::uint64_t kPixelsPerLine = 384;
    static constexpr std::uint64_t kLinesPerFrame = 262;

    // Time given to the Z80 to boot before the first command.
    static constexpr std::uint64_t kWarmupChunkTicks = 256;
    static constexpr std::uint64_t kBootWarmupTicks = 256ull * 768;

    // The Music Stop track's command: the board only starts again.
    static constexpr std::uint8_t kStopCommand = 0xFF;
    static constexpr std::uint8_t kIdleLatchValue = 0xFF;
    static constexpr std::uint64_t kCommandHoldTicks = kNativeRuntimeTickRateHz / 60;
    static constexpr std::uint32_t kChipCount = 2;
    static constexpr std::uint32_t kChannelCount = kChipCount * Ay8910DeviceAdapter::kChannelCount;

    Capcom1942Machine(std::vector<std::uint8_t> sound_rom, std::vector<std::uint8_t> irq_prom);
    ~Capcom1942Machine() override;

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
    // Writes command latch 0 or 1 as the main CPU does.
    void LatchForTest(int which, std::uint8_t value) {
        latch_[which & 1] = value;
        command_ends_ = 0;
    }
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
    std::uint64_t LineTicks(std::uint64_t line) const;

    std::vector<std::uint8_t> irq_prom_;
    std::array<std::uint8_t, 2> latch_{};
    std::uint64_t command_ends_ = 0;  // tick at which latch 0 goes back to idle (0: no command is held)
    std::uint64_t line_ = 0;  // the next scanline to start

    std::vector<std::uint8_t> sound_rom_;
    std::array<std::uint8_t, 0x800> ram_{};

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
