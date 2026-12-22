// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/m37710/mame_derived_m37702_adapter.h"
#include "devices/sound/c352/c352_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// The sound board of Namco NB-1: a C75 (M37702 with an on-chip BIOS, 8.064MHz instruction clock) running the game's
// sound program from a ROM, and a C352 (32 PCM voices, 84kHz). The main CPU sends a request by writing 0x4000 | number into
// a free word of the 16-word mailbox at the start of the shared RAM (MCU 0x4000); the sound program acknowledges with bit 15.
// The Machine writes the request itself; the main CPU is not emulated.
class NamcoNb1Machine final : public IMachine {
public:
    // The boards that pair a Namco M37702 sound processor with a C352: the clocks, the places the program ROM
    // appears in the processor's address space and whether the board raises the two 60 Hz interrupts.
    struct Config {
        std::uint32_t mcuCycleHz;   // one instruction cycle (the input clock / 2)
        std::uint32_t c352ClockHz;
        bool periodicIrqs;
        std::uint8_t port4;         // what the processor reads from port 4
        std::array<std::uint32_t, 3> programBases;  // where the program ROM appears (0 = unused)
        std::uint32_t requestSlot;  // the shared-RAM word the request is written to
        std::uint64_t bootFrames;   // how long the start-up of the sound program takes (192kHz frames)
        // A shared-RAM word the game's main program sets once its sound set-up is done (0 = none): the sound program keeps its
        // own start value until then, which changes how it pans the voices.
        std::uint32_t setupWordAddress = 0;
        std::uint16_t setupWordValue = 0;
    };
    static constexpr Config kNb1{8'064'000, 24'192'000, true, 0xFF, {0x200000, 0, 0}, 0x4000, 96'000};
    static constexpr Config kSystem11{8'467'200, 25'401'600, true, 0xFF, {0x080000, 0x200000, 0x280000}, 0x4000, 96'000};
    static constexpr Config kSoulEdge{8'467'200, 25'401'600, true, 0xFF, {0x080000, 0x200000, 0x280000}, 0x4000, 96'000, 0x448A, 0x0000};
    static constexpr Config kSystem22{8'192'000, 24'576'000, false, 0x10, {0x200000, 0, 0}, 0x5000, 614'400};
    static constexpr std::uint32_t kC352Divider = 288;
    static constexpr std::uint64_t kCyclesPerC352Sample = 96;  // the same for every board above
    static constexpr std::uint64_t kIrqPeriodTicks = 3200;  // 60Hz
    static constexpr std::uint64_t kSliceTicks = 32;

    static constexpr std::uint32_t kMailbox = 0x4000;
    static constexpr std::uint16_t kRequestFlag = 0x4000;
    static constexpr std::uint8_t kControlTrackBit = 0x80;

    static constexpr std::size_t kBiosSize = 0x4000;
    static constexpr std::size_t kProgramSize = 0x80000;
    static constexpr std::size_t kSampleImageSize = 0x1000000;
    static constexpr std::uint64_t kBlockFrames = 256;

    NamcoNb1Machine(const Config& config, std::vector<std::uint8_t> bios, std::vector<std::uint8_t> program, std::vector<std::uint8_t> samples);
    ~NamcoNb1Machine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    bool AcceptsWideCommand() const override { return true; }
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test-only observation point: (word offset, data, mask, MCU cycle) of every write to the C352.
    using WriteObserver = std::function<void(std::uint32_t, std::uint16_t, std::uint16_t, std::uint64_t)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }
    std::uint64_t McuCyclesForTest() const { return cpu_cycles_done_; }
    std::uint16_t SharedWordForTest(std::uint32_t mcu_address) const { return SharedWord(mcu_address); }
    void WriteSharedWordForTest(std::uint32_t mcu_address, std::uint16_t value) { SetSharedWord(mcu_address, value); }
    std::uint32_t McuPcForTest() const { return cpu_->Snapshot().pc; }

private:
    std::uint16_t ExternalRead(std::uint32_t address, std::uint16_t mask);
    void ExternalWrite(std::uint32_t address, std::uint16_t data, std::uint16_t mask);
    std::uint16_t SharedWord(std::uint32_t mcu_address) const;
    void SetSharedWord(std::uint32_t mcu_address, std::uint16_t value);
    std::uint64_t McuNowCycles() const;
    void SyncC352(std::uint64_t samples);
    void SyncC352ToCpu();
    void RunSlice(std::uint64_t sliceEndTicks);
    void UpdateChannelRouting();
    void RunBootWarmup();
    void ApplyGameSetup();
    void CreateCpu();
    void ResetState();

    Config config_;
    std::vector<std::uint8_t> bios_;
    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> samples_;
    std::array<std::uint8_t, 0x8000> shared_{};  // MCU 0x4000-0xBFFF

    DeviceManager device_manager_;
    std::unique_ptr<MameDerivedM37702Adapter> cpu_;
    C352DeviceAdapter* c352_ = nullptr;
    ClockConverter clock_converter_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t cpu_cycles_done_ = 0;
    std::uint64_t c352_samples_done_ = 0;
    std::uint64_t c352_block_end_samples_ = 0;
    std::uint64_t irq_pulses_ = 0;
    std::uint8_t port6_ = 0;
    bool command_sent_since_reset_ = false;

    std::vector<std::vector<float>> c352_scratch_;
    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    WriteObserver write_observer_;
};
