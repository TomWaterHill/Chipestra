// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/segaorun.cpp, src/mame/sega/segaybd.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sega/outrun/outrun_memory_map.h"
#include "devices/sound/segapcm/segapcm_device_adapter.h"
#include "devices/sound/ym2151/ym2151_device_adapter.h"
#include "chipestra_abi.h"
#include "machine_registry.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// What differs between the Sega sound boards made of a Z80, a YM2151 and a SegaPCM (memory 0x0000-0xEFFF ROM,
// 0xF000 SegaPCM, 0xF800 RAM; I/O 0x00 YM2151, 0x40 command latch, which raises NMI).
struct SegaPcmBoardConfig {
    std::uint64_t cpuClockHz;      // Z80, YM2151 and SegaPCM input clock
    bool timerIrqWired;            // the YM2151's interrupt output drives the Z80's IRQ
    int pcmBank;                   // SegaPCM bank selector
    std::size_t pcmSocketPitch;    // sample ROM socket N starts at N * pitch and a smaller ROM repeats to fill it
    std::uint64_t bootWarmupFrames;
    // How the main processor hands over a command. period == 0: one latch write. Otherwise, every `period` Z80 cycles
    // it writes `slots` bytes `slotCycles` apart: the command (or `idle`) first, zeros after it. A command is sent
    // once: Turbo OutRun's sound program takes a second copy of a song as a request to fade it out and start it again.
    std::uint64_t period = 0;
    std::uint32_t slots = 1;
    std::uint64_t slotCycles = 0;
    std::uint8_t idle = 0x00;
};

// The sound Z80 of a board that has no main processor here: a command is written to the latch and the NMI raised,
// as the main processor does. Selecting another track starts the board again from power-on, because the games'
// drivers have no single "stop everything" request.
//
// LogicalChannels: 8 YM2151 FM channels (ids 0-7), then 16 SegaPCM voices (ids 8-23).
class SegaPcmBoardMachine final : public IMachine {
public:
    // Per-speaker route gains in MAME's machine configurations of both boards.
    static constexpr float kYm2151RoutingGain = 0.30f;
    static constexpr float kSegaPcmRoutingGain = 0.70f;
    // The Z80 runs in slices this long, so that a timer interrupt is not delayed to the end of a block.
    static constexpr std::uint64_t kRunSliceCycles = 64;
    static constexpr std::size_t kMaxPcmSockets = 16;

    SegaPcmBoardMachine(const SegaPcmBoardConfig& config, std::vector<std::uint8_t> z80Rom, std::vector<std::uint8_t> pcmRom);

    // Resources "soundcpu" and "pcm1".."pcm16" laid out as `config` says.
    static std::unique_ptr<IMachine> Create(const SegaPcmBoardConfig& config, const MachineResources& resources);

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;

    // What the sound Z80 does on its bus, and a latch write as the main processor makes it (tests).
    struct BusEvent {
        char kind;  // 'Y' YM2151 data (address = register), 'P' SegaPCM register, 'L' latch read
        std::uint8_t address;
        std::uint8_t value;
    };
    void SetBusObserverForTest(std::function<void(const BusEvent&)> observer) { observer_ = std::move(observer); }
    void WriteLatchForTest(std::uint8_t value) { WriteLatch(value); }
    // Stops the stand-in for the main processor, so that a recording's own latch writes can be replayed.
    void DisableMainProcessorForTest() { mainProcessorOff_ = true; }

private:
    void SyncSoundDevices(std::uint64_t cycleMark);
    void WriteLatch(std::uint8_t value);
    void RunMainProcessor(std::uint64_t cyclesSinceReset);
    bool mainProcessorOff_ = false;
    void ApplyYm2151Routing(std::uint32_t channel, bool mark);
    void ApplyPcmRouting(std::uint32_t voice, bool mark);

    SegaPcmBoardConfig config_;
    std::function<void(const BusEvent&)> observer_;
    std::vector<std::uint8_t> z80_rom_;
    std::vector<std::uint8_t> pcm_rom_;
    OutRunMemoryMap memory_map_;
    std::unique_ptr<DeviceManager> device_manager_;
    MameDerivedZ80Adapter* z80_ = nullptr;
    Ym2151DeviceAdapter* ym2151_ = nullptr;
    SegaPcmDeviceAdapter* segapcm_ = nullptr;
    ClockConverter clock_converter_;
    std::uint64_t ticks_processed_ = 0;
    std::uint64_t cycles_executed_ = 0;
    std::uint64_t sync_cursor_ = 0;       // cycles of the current Render() the sound devices have reached
    std::uint64_t slice_start_ = 0;       // cycles of the current Render() before the running slice
    std::uint8_t latched_value_ = 0;
    std::uint8_t ym2151_address_ = 0;
    bool command_sent_ = false;
    std::uint8_t pending_command_ = 0;
    bool pending_ = false;
    std::uint64_t next_write_ = 0;  // Z80 cycles since reset
    std::uint32_t slot_ = 0;
    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    LogicalChannelSink* render_sink_ = nullptr;
    std::array<std::array<float, 2>, Ym2151DeviceAdapter::kChannelCount + SegaPcmDeviceAdapter::kVoiceCount> routing_{};
    std::vector<std::vector<float>> ym_scratch_;
    std::vector<std::vector<float>> pcm_scratch_;
};
