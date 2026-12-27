// license:BSD-3-Clause
// copyright-holders:Paul Leaman
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/cps1.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sound/okim6295/okim6295_device_adapter.h"
#include "devices/sound/ym2151/ym2151_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// The sound side of the Capcom CPS-1 boards: a Z80, a YM2151 and an OKI M6295. The 68000 is not emulated; on the
// sound side it only writes the two command latches.
//
//   0x0000-0x7FFF  ROM
//   0x8000-0xBFFF  16KB window onto the ROM from 0x8000, one of two banks (0xF004, bit 0)
//   0xD000-0xD7FF  RAM
//   0xF000-0xF001  YM2151 (its IRQ drives the Z80's INT)
//   0xF002         OKI M6295
//   0xF006         the OKI's pin 7 (sample rate select)
//   0xF008         command latch
//   0xF00A         fade latch (0 on the arcade boards)
//
// A command takes the place of the idle value 0xFF in the latch for one video frame.
//
// The CPS Changer games use the two latches as a pair: the fade latch is 0xFF while there is no command, and a
// command is the latch's value together with a fade latch value (0 for the songs); the latch idles at 0.
//
// Switching songs (and the Music Stop track, command 0xFF) starts again from a full Reset().
//
// LogicalChannels: YM2151 FM 1-8 (ids 0-7), OKI M6295 voices 1-4 (ids 8-11).
class Cps1Machine final : public IMachine {
public:
    static constexpr ClockRate kZ80ClockRate{3'579'545};  // also the YM2151's clock
    static constexpr ClockRate kOkiClockRate{1'000'000};

    // The video frame of the board: 8MHz pixel clock, 512 x 262 pixels (about 59.64Hz).
    static constexpr std::uint64_t kPixelsPerFrame = 512ull * 262;
    static constexpr std::uint64_t kPixelClockHz = 8'000'000;

    // Time given to the Z80 to boot before the first command (rounded to render chunks).
    static constexpr std::uint64_t kWarmupChunkTicks = 256;
    static constexpr std::uint64_t kBootWarmupTicks = 256ull * 192;

    static constexpr std::uint8_t kIdleLatchValue = 0xFF;

    // How the 68000 uses the latches.
    enum class Latches { Arcade, Changer };

    // The board's mono output takes each YM2151 output at 0.35 and the M6295 at 0.30.
    static constexpr float kYm2151RouteGain = 0.35f;
    static constexpr float kOkiRouteGain = 0.30f;

    static constexpr std::size_t kSoundRomSize = 0x10000;
    static constexpr std::size_t kOkiRomSize = 0x40000;

    static constexpr std::uint32_t kYm2151Base = 0;
    static constexpr std::uint32_t kOkiBase = kYm2151Base + Ym2151DeviceAdapter::kChannelCount;
    static constexpr std::uint32_t kChannelCount = kOkiBase + Okim6295DeviceAdapter::kVoiceCount;

    // `sound_rom` is the Z80's program file (64KB), `oki_rom` the sample ROMs (up to 256KB; empty for a board
    // without samples).
    Cps1Machine(std::vector<std::uint8_t> sound_rom, std::vector<std::uint8_t> oki_rom, Latches latches = Latches::Arcade);
    ~Cps1Machine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t) override {}

    // Test-only observation points.
    Ym2151DeviceAdapter& Ym2151ForTest() { return *ym2151_; }
    std::uint8_t ReadMemoryForTest(std::uint16_t address) { return Read(address); }
    void WriteMemoryForTest(std::uint16_t address, std::uint8_t value) { Write(address, value); }
    std::uint8_t LatchValueForTest() const { return latch_; }
    // Writes a latch as the 68000 does; from then on the latches only change through these functions.
    void SetLatchForTest(std::uint8_t value) {
        latch_ = value;
        latch_driven_by_test_ = true;
    }
    void SetFadeLatchForTest(std::uint8_t value) {
        fade_latch_ = value;
        latch_driven_by_test_ = true;
    }
    std::uint64_t Pin7LowWritesForTest() const { return pin7_low_writes_; }
    // Every write to the YM2151 (register, value) and to the M6295 (register 0x100, value), with the Z80's cycle.
    using WriteObserver = std::function<void(std::uint64_t cycle, std::uint16_t reg, std::uint8_t value)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }

private:
    void ResetState();
    void RunWarmup();
    std::uint8_t Read(std::uint16_t address);
    void Write(std::uint16_t address, std::uint8_t value);
    void RunCpuUpToTicks(std::uint64_t absoluteTicks);
    void SyncSound(std::uint64_t cpu_cycle_mark);
    std::uint64_t CurrentBlockCycles() const { return block_base_cycles_ + cpu_->CyclesConsumedThisCall(); }
    std::uint64_t FrameEndTicks(std::uint64_t frame) const;
    void UpdateChannelRouting();

    std::vector<std::uint8_t> sound_rom_;
    std::vector<std::uint8_t> oki_rom_;
    std::array<std::uint8_t, 0x800> ram_{};
    std::uint8_t bank_ = 0;

    DeviceManager device_manager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    Ym2151DeviceAdapter* ym2151_ = nullptr;
    Okim6295DeviceAdapter* oki_ = nullptr;

    ClockConverter clock_converter_;  // canonical ticks -> Z80 / YM2151 cycles
    ClockConverter oki_converter_;    // canonical ticks -> M6295 clocks

    std::uint8_t IdleLatch() const { return latches_ == Latches::Changer ? 0x00 : kIdleLatchValue; }
    std::uint8_t IdleFadeLatch() const { return latches_ == Latches::Changer ? 0xFF : 0x00; }

    Latches latches_ = Latches::Arcade;
    std::uint8_t latch_ = kIdleLatchValue;
    std::uint8_t fade_latch_ = 0x00;
    std::uint8_t ym_address_ = 0;
    bool pending_command_valid_ = false;
    std::uint8_t pending_command_ = 0;
    bool command_sent_since_reset_ = false;
    bool latch_driven_by_test_ = false;

    std::uint64_t cumulative_ticks_processed_ = 0;
    std::uint64_t cpu_cycles_executed_ = 0;
    std::uint64_t oki_clocks_rendered_ = 0;
    std::uint64_t frames_delivered_ = 0;
    std::uint64_t pin7_low_writes_ = 0;
    std::uint64_t sound_sync_cursor_ = 0;
    std::uint64_t block_base_cycles_ = 0;

    WriteObserver write_observer_;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> ym2151_scratch_;
    std::vector<std::vector<float>> oki_scratch_;
};
