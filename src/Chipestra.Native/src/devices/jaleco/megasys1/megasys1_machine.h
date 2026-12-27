// license:BSD-3-Clause
// copyright-holders:Luca Elia, David Haywood
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/jaleco/megasys1.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/m68000/mame_derived_m68000_adapter.h"
#include "devices/sound/okim6295/okim6295_device_adapter.h"
#include "devices/sound/ym2151/ym2151_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// The sound side of the Jaleco Mega System 1 boards of type A: a 68000, a YM2151 and two OKI M6295. The main CPU is not
// emulated; on the sound side it only writes the 16-bit command latch, and each write raises the sound CPU's
// interrupt 4. The games write the latch once every video frame with the value of the moment (0 while there is
// nothing to play).
//
//   0x000000-0x01FFFF  ROM
//   0x040000-0x040001  command latch (16 bits)
//   0x060000-0x060001  answer to the main CPU (ignored)
//   0x080000-0x080003  YM2151 (odd bytes; its IRQ also raises interrupt 4)
//   0x0A0000-0x0A0003  OKI M6295 #1 (odd bytes; the status reads as 0 on this board)
//   0x0C0000-0x0C0003  OKI M6295 #2
//   0x0E0000-0x0FFFFF  RAM (64KB, mirrored)
//
// Switching songs (and the Music Stop track, command 0xFF) starts again from a full Reset().
//
// LogicalChannels: YM2151 FM 1-8 (ids 0-7), OKI M6295 #1 voices (ids 8-11) and #2 voices (ids 12-15).
class Megasys1Machine final : public IMachine {
public:
    static constexpr ClockRate kCpuClockRate{7'000'000};
    static constexpr ClockRate kYmClockRate{3'500'000};
    static constexpr ClockRate kOkiClockRate{4'000'000};

    static constexpr std::uint64_t kWarmupChunkTicks = 256;
    static constexpr std::uint64_t kBootWarmupTicks = 256ull * 192;
    static constexpr std::uint16_t kStopCommand = 0xFF;

    // The video frame of the board: 6MHz pixel clock, 384 x 278 pixels (about 56.2Hz).
    static constexpr std::uint64_t kPixelsPerFrame = 384ull * 278;
    static constexpr std::uint64_t kPixelClockHz = 6'000'000;

    // Each YM2151 output goes to its own speaker at 0.80; each M6295 goes to both at 0.30.
    static constexpr float kYm2151RouteGain = 0.80f;
    static constexpr float kOkiRouteGain = 0.30f;

    static constexpr std::size_t kProgramSize = 0x20000;
    static constexpr std::size_t kOkiRomSize = 0x40000;

    static constexpr std::uint32_t kYm2151Base = 0;
    static constexpr std::uint32_t kOki1Base = kYm2151Base + Ym2151DeviceAdapter::kChannelCount;
    static constexpr std::uint32_t kOki2Base = kOki1Base + Okim6295DeviceAdapter::kVoiceCount;
    static constexpr std::uint32_t kChannelCount = kOki2Base + Okim6295DeviceAdapter::kVoiceCount;

    // `program` is the sound CPU's image in bus order (even byte first).
    Megasys1Machine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> oki1_rom,
                    std::vector<std::uint8_t> oki2_rom);
    ~Megasys1Machine() override;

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
    std::uint8_t ReadMemoryForTest(std::uint32_t address) { return Read(address); }
    void WriteMemoryForTest(std::uint32_t address, std::uint8_t value) { Write(address, value); }
    // A write of the main CPU to the command latch, with its interrupt.
    void SetLatchForTest(std::uint16_t value) {
        latch_driven_by_test_ = true;
        WriteLatch(value);
    }
    // Every write to the YM2151 (register, value) and to the two M6295 (register 0x100 and 0x200, value), with the
    // sound CPU's cycle.
    using WriteObserver = std::function<void(std::uint64_t cycle, std::uint16_t reg, std::uint8_t value)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }

private:
    void ResetState();
    void RunWarmup();
    std::uint8_t Read(std::uint32_t address);
    void Write(std::uint32_t address, std::uint8_t value);
    void RunCpuUpTo(std::uint64_t targetCycles);
    void SyncYm(std::uint64_t cpuCycle);
    void SyncOki(std::uint64_t cpuCycle);
    void UpdateInterruptLevel();
    void WriteLatch(std::uint16_t value);
    std::uint64_t FrameEndTicks(std::uint64_t frame) const;
    std::uint64_t AccessCycle() const;
    void UpdateChannelRouting();

    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> oki1_rom_;
    std::vector<std::uint8_t> oki2_rom_;
    std::vector<std::uint8_t> ram_;

    DeviceManager device_manager_;
    MameDerivedM68000Adapter* cpu_ = nullptr;
    Ym2151DeviceAdapter* ym2151_ = nullptr;
    Okim6295DeviceAdapter* oki1_ = nullptr;
    Okim6295DeviceAdapter* oki2_ = nullptr;

    ClockConverter clock_converter_;  // canonical ticks -> sound CPU cycles

    std::uint16_t latch_ = 0;
    bool latch_driven_by_test_ = false;
    std::uint64_t frames_delivered_ = 0;
    std::uint8_t ym_address_ = 0;
    bool irq_pending_ = false;  // interrupt 4, held until the CPU takes it
    bool command_sent_since_reset_ = false;

    std::uint64_t cumulative_ticks_processed_ = 0;
    std::uint64_t cycles_ = 0;
    std::uint64_t ym_clocks_rendered_ = 0;
    std::uint64_t oki_clocks_rendered_ = 0;

    WriteObserver write_observer_;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> ym2151_scratch_;
    std::vector<std::vector<float>> oki1_scratch_;
    std::vector<std::vector<float>> oki2_scratch_;
};
