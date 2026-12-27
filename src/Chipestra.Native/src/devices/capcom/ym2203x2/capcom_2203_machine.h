// license:BSD-3-Clause
// copyright-holders:Paul Leaman, Pierpaolo Prazzoli
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/1943.cpp, gng.cpp, lwings.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sound/ym2203/ym2203_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// The sound side of Capcom's boards with a Z80 and two YM2203 (1943, Ghosts'n Goblins, the Legendary Wings board).
// The main CPU is not emulated; on the sound side it only writes the command latch.
//
//   0x0000-0x7FFF  ROM
//   0xC000-0xC7FF  RAM
//   0xC800         command latch
//   0xE000-0xE001  YM2203 #1
//   0xE002-0xE003  YM2203 #2
//
// The YM2203s have no interrupt line; the Z80 is interrupted four times a video frame (or at a fixed 240Hz).
//
// A command takes the place of the idle value 0xFF in the latch for one video frame. Switching songs (and the Music
// Stop track, command 0xFF) starts again from a full Reset().
//
// LogicalChannels: for each YM2203 FM 1-3 and SSG 1-3 (ids 0-11).
class Capcom2203Machine final : public IMachine {
public:
    static constexpr ClockRate kZ80ClockRate{3'000'000};
    static constexpr ClockRate kYmClockRate{1'500'000};

    struct Board {
        std::uint64_t timeBaseHz;                 // the clock the interrupt times are counted with
        std::uint64_t period;                     // one period of the interrupt pattern
        std::array<std::uint64_t, 4> interrupts;  // the times of the interrupts in a period (1..period)
        std::size_t interruptCount;
        float ssgRouteGain;  // one SSG channel to the mono speaker
        float fmRouteGain;   // the FM mix to the mono speaker
    };

    // 1943: 6MHz pixel clock, 384 x 262 pixels, interrupts on the scanlines 32, 96, 160 and 224.
    static const Board kBoard1943;
    // Ghosts'n Goblins: 240 interrupts a second.
    static const Board kBoardGng;
    // Legendary Wings: 6MHz pixel clock, 384 x 282 pixels, interrupts on the scanlines 32, 96, 160 and 224.
    static const Board kBoardLwings;

    // Time given to the Z80 to boot before the first command (about a second; the sound programs take most of it).
    static constexpr std::uint64_t kWarmupChunkTicks = 256;
    static constexpr std::uint64_t kBootWarmupTicks = 256ull * 768;

    static constexpr std::uint8_t kIdleLatchValue = 0xFF;
    static constexpr std::uint64_t kCommandHoldTicks = kNativeRuntimeTickRateHz / 60;
    static constexpr std::size_t kSoundRomSize = 0x8000;
    static constexpr std::uint32_t kChipCount = 2;
    static constexpr std::uint32_t kChannelCount = kChipCount * Ym2203DeviceAdapter::kChannelCount;

    Capcom2203Machine(const Board& board, std::vector<std::uint8_t> sound_rom);
    ~Capcom2203Machine() override;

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
    // Writes the command latch as the main CPU does, without a reset.
    void SetLatchForTest(std::uint8_t value) {
        latch_ = value;
        command_ends_ = 0;
    }
    // Every write to the YM2203s (chip 0 or 1, register, value), with the Z80's cycle.
    using WriteObserver = std::function<void(std::uint64_t cycle, int chip, std::uint8_t reg, std::uint8_t value)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }

private:
    void ResetState();
    void RunWarmup();
    std::uint8_t Read(std::uint16_t address);
    void Write(std::uint16_t address, std::uint8_t value);
    void SyncSound(std::uint64_t cpu_cycle_mark);
    void RunCpuUpToTicks(std::uint64_t absoluteTicks);
    std::uint64_t InterruptTicks(std::uint64_t number) const;

    const Board board_;
    std::vector<std::uint8_t> sound_rom_;
    std::array<std::uint8_t, 0x800> ram_{};

    DeviceManager device_manager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    std::array<Ym2203DeviceAdapter*, kChipCount> ym_{};

    ClockConverter clock_converter_;  // canonical ticks -> Z80 cycles

    std::uint8_t latch_ = kIdleLatchValue;
    std::uint64_t command_ends_ = 0;  // tick at which the latch goes back to idle (0: no command is held)
    std::array<std::uint8_t, kChipCount> ym_address_{};
    bool command_sent_since_reset_ = false;

    std::uint64_t cumulative_ticks_processed_ = 0;
    std::uint64_t cpu_cycles_executed_ = 0;
    std::uint64_t interrupts_delivered_ = 0;
    std::uint64_t sound_sync_cycle_ = 0;  // the Z80 cycle up to which the YM2203s have run

    WriteObserver write_observer_;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::array<std::vector<std::vector<float>>, kChipCount> ym_scratch_;
};
