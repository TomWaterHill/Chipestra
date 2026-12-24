// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/segahang.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sega/xboard/xboard_command_interface.h"
#include "devices/sound/segapcm/segapcm_discrete_device_adapter.h"
#include "devices/sound/ym2203/ym2203_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

// The sound board of the arcade Space Harrier: a sound Z80, a YM2203 and the 8-voice SegaPCM. The main and sub 68000s,
// the 8751 and the video hardware are not emulated; the main CPU's only part in
// the sound is the 8255 that writes a command byte into the sound latch and
// raises the Z80's NMI, which Send() reproduces.
//
// Wiring (MAME segahang.cpp, sound_board_2203):
//   Z80 4MHz (8MHz crystal / 2); ROM 0x0000-0x7FFF; RAM 0xC000-0xC7FF mirrored
//   at 0xC800; YM2203 at 0xD000/0xD001 (mirror 0x0FFE); SegaPCM at
//   0xE000-0xE0FF (mirror 0x0F00); I/O port 0x40 (mirror 0x3F) reads the sound
//   latch, which also drops the NMI. The YM2203's IRQ pin is the Z80 INT line.
//   Unmapped reads return 0xFF.
//
// LogicalChannels: YM2203 FM 1-3 (ids 0-2), YM2203 SSG 1-3 (ids 3-5), then 8
// SegaPCM voices (ids 6-13).
class SpaceHarrierMachine final : public IMachine {
public:
    static constexpr ClockRate kZ80ClockRate{4'000'000};

    // The sound driver boots before its first command can be taken: Initialize()
    // runs the Z80 for this many canonical frames (audio discarded).
    static constexpr std::uint64_t kBootWarmupFrames = 256ull * 128;

    // Routing gains, from MAME's sound_board_2203 (segahang.cpp, tag mame0289;
    // license BSD-3-Clause, copyright-holders Aaron Giles). Every route goes to
    // both speakers: each YM2203 SSG channel 0.05, the FM mix 0.15, the SegaPCM
    // 0.40 per side. A LogicalChannel's RoutingGain is twice the per-side gain
    // (the mixer's center pan puts half on each side), as on Out Run.
    static constexpr float kYm2203SsgRoutingGain = 0.05f * 2.0f;
    static constexpr float kYm2203FmRoutingGain = 0.15f * 2.0f;
    static constexpr float kSegaPcmRoutingGain = 0.40f;

    SpaceHarrierMachine(std::vector<std::uint8_t> z80_rom, std::vector<std::uint8_t> pcm_rom,
                  std::uint64_t warmup_frames = kBootWarmupFrames);

    // How often the YM2203 timers are looked at: 64 Z80 cycles are 16 microseconds.
    static constexpr std::uint64_t kTimerRunSliceCycles = 64;
    // 0 (the default) runs the Z80 a whole block at a time. Set before Initialize().
    void SetRunSliceCycles(std::uint64_t cycles) { run_slice_cycles_ = cycles; }

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;

    // Test-only observation points (not part of IMachine).
    MameDerivedZ80Adapter& Z80ForTest() { return *z80_; }
    Ym2203DeviceAdapter& Ym2203ForTest() { return *ym2203_; }
    SegaPcmDiscreteDeviceAdapter& SegaPcmForTest() { return *segapcm_; }
    std::uint8_t ReadMemoryForTest(std::uint16_t address) const;

    // Observation hooks for diagnostics and the comparison against the original
    // board's recorded writes. Not part of the production path.
    struct BusEvent {
        enum class Kind : std::uint8_t { LatchRead, YmAddress, YmData, PcmWrite };
        Kind kind;
        std::uint64_t z80Cycle;  // cumulative Z80 cycles since the last Reset()
        std::uint8_t address;
        std::uint8_t value;
    };
    using BusObserver = std::function<void(const BusEvent&)>;
    void SetBusObserverForTest(BusObserver observer) { bus_observer_ = std::move(observer); }
    std::uint64_t Z80CyclesForTest() const { return cumulative_cycles_executed_; }
    // Latches a byte and raises the NMI exactly as the original board's main CPU does, with no reset of the
    // machine first (SendCommand() restarts the machine between commands).
    // Pulses the sound Z80's RESET line (the main CPU's PPI port B bit 5); the chips are not reset.
    void ResetZ80ForTest() { z80_->ResetLine(); }
    void SendLatchForTest(std::uint8_t value) {
        MusicCommand command{};
        command.Kind = MusicCommandKind::Raw;
        command.Value = value;
        command_interface_->Send(command);
    }

private:
    std::uint8_t ReadMemory(std::uint16_t address);
    void WriteMemory(std::uint16_t address, std::uint8_t value);
    std::uint8_t ReadPort(std::uint8_t port);
    void WritePort(std::uint8_t port, std::uint8_t value);
    void SyncSoundDevices(std::uint64_t z80CycleMark);
    void UpdateChannelStereoRouting();
    std::uint64_t CurrentCycle() const;
    void StartDevices();

    std::vector<std::uint8_t> z80_rom_;
    std::vector<std::uint8_t> pcm_rom_;
    std::uint64_t warmup_frames_;
    std::array<std::uint8_t, 0x800> ram_{};
    DeviceManager device_manager_;
    MameDerivedZ80Adapter* z80_ = nullptr;
    Ym2203DeviceAdapter* ym2203_ = nullptr;
    SegaPcmDiscreteDeviceAdapter* segapcm_ = nullptr;
    std::unique_ptr<XBoardCommandInterface> command_interface_;
    ClockConverter clock_converter_;
    std::uint64_t cumulative_ticks_processed_ = 0;
    std::uint64_t cumulative_cycles_executed_ = 0;
    std::uint64_t block_base_cycles_ = 0;
    std::uint64_t sound_sync_cursor_ = 0;
    std::uint64_t run_slice_cycles_ = 0;
    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    bool command_sent_since_reset_ = false;
    std::vector<std::vector<float>> ym_scratch_;
    std::vector<std::vector<float>> pcm_scratch_;
    std::uint8_t ym_address_ = 0;
    BusObserver bus_observer_;
};
