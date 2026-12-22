// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "mame_route.h"
#include "devices/cpu/m6809/mame_derived_m6809_adapter.h"
#include "devices/sound/namco_wsg/namco_wsg_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// The sound hardware of the Namco boards of the Super Pac-Man / Mappy family (Mappy, The Tower of Druaga, Grobda, ...):
// the second MC6809E (the sound CPU) runs the sound program from its ROM and writes the voice registers of the 15XX that
// share the first 64 bytes of a 1KB RAM with the main CPU; the rest of that RAM is where the main CPU leaves the sound
// requests. The main CPU is not emulated: SendCommand() writes the request byte the game's main CPU would write.
//
// The game's main CPU holds the sound CPU in reset while it tests its RAM at power-on and releases it twice: the first run
// ends when the main CPU asserts the reset line again. The Machine repeats that sequence during its start-up; the times
// come from the game's <driver>:
//   <driver sub_reset_ms="251" sub_release_ms="313" handshake="true"/>
// (when the main CPU asserts the reset line again and when it releases it, in milliseconds after the first release).
//
// MusicCommand::Value is (offset << 8) | value: `offset` is the request byte's offset in the shared RAM (the sound CPU's
// 0x0000-0x03FF window, the main CPU's 0x4000-0x43FF), `value` what the main CPU writes there.
class NamcoMappyMachine final : public IMachine {
public:
    // The board layouts of the family. Mappy: the sound CPU enables its interrupt through an LS259 latch (1.536 MHz CPU, 24 kHz
    // 15XX). Gaplus: the same clocks, the interrupt is enabled by writes to 0x4000-0x7FFF. Toypop and Libble Rabble: the same clocks,
    // with an interrupt that fires at 60 Hz whatever the program does.
    enum class Board { Mappy, Gaplus, Toypop, Liblrabl };

    // 18.432MHz / 3 / 4 (Mappy, Gaplus).
    static constexpr ClockRate kCpuClockRate{1'536'000};
    // 18.432MHz / 768 (Mappy, Gaplus).
    static constexpr ClockRate kChipClockRate{24'000};
    // Vblank, 192000 / 60.606... ticks.
    static constexpr std::uint64_t kVblankPeriodTicks = 3168;
    static constexpr std::size_t kSharedRamSize = 0x400;
    static constexpr std::size_t kRegisterWindowSize = 0x40;
    static constexpr std::size_t kWaveRomSize = 0x100;
    // MusicCommand::Auxiliary bit (<track repeat="true">): the request byte is written again at every vblank, as the
    // game's main CPU does while a continuous sound plays.
    static constexpr std::uint8_t kRepeatRequestBit = 0x20;
    // Auxiliary bit 7 marks a control track (the Music Stop).
    static constexpr std::uint8_t kControlTrackBit = 0x80;
    // MusicCommand::Auxiliary bit (<track request="..."> naming the one address of <driver requests="...">): the main CPU writes 1 to
    // that second slot together with the request, as the game's sound test does for a number that needs it.
    static constexpr std::uint8_t kExtraRequestBit = 0x10;

    static constexpr std::uint64_t kBootWarmupFrames = 192'000ull;  // 1.0 s
    static constexpr std::uint64_t kBlockFrames = 256;

    // Output gain of one voice at full volume: the MAME drivers of these boards route the 15XX to a mono speaker at 1.0,
    // so each speaker receives the voice at 1.0 times MAME's own scale.
    static constexpr float kRoutingGain =
        mame_route::FromRoute({1.0f, mame_route::Speaker::Both}, mame_route::kNamco8VoiceScale).gain;

    struct DriverConfig {
        std::uint32_t subResetMs = 0;    // 0: the sound CPU simply runs from the power-on
        std::uint32_t subReleaseMs = 0;
        bool handshake = false;          // the sound program waits for a two-word start-up handshake from the main CPU
        std::uint32_t extraRequestOffset = 0;  // the slot a track with request="..." also writes 1 to (0: none)
    };
    // Parses <driver sub_reset_ms sub_release_ms>; returns false (with a message) when an attribute is not a number.
    static bool ParseDriverConfig(const std::string& driverXml, DriverConfig& out, std::string* error);

    NamcoMappyMachine(std::vector<std::uint8_t> sub_rom, std::vector<std::uint8_t> wave_rom, DriverConfig driver = DriverConfig{}, Board board = Board::Mappy);
    ~NamcoMappyMachine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test-only observation points.
    MameDerivedM6809Adapter& CpuForTest() { return *cpu_; }
    NamcoWsgDeviceAdapter& ChipForTest() { return *chip_; }
    std::uint8_t ReadSharedRamForTest(std::uint16_t offset) const { return shared_ram_[offset & (kSharedRamSize - 1)]; }
    // Writes a byte into the shared RAM as the main CPU does (no chip side effect for offsets of 0x40 and above).
    void MainWriteForTest(std::uint16_t offset, std::uint8_t value) { shared_ram_[offset & (kSharedRamSize - 1)] = value; }
    // Back to the power-on state with no start-up run.
    void PowerOnWithoutWarmupForTest() { ResetState(); channels_registered_ = false; }
    void SetFirstVblankTickForTest(std::uint64_t tick) { first_vblank_tick_ = tick; }
    // The main CPU's latch holds the sound CPU in reset (true) or releases it (false: the CPU restarts at its reset vector,
    // the RAM and the chip keep their state).
    void SetSubCpuResetForTest(bool held);
    // Called for every sound CPU write into the chip's register window: (offset, value).
    using RegisterObserver = std::function<void(std::uint16_t, std::uint8_t)>;
    void SetRegisterWriteObserverForTest(RegisterObserver observer) { register_observer_ = std::move(observer); }
    double CpuSecondsForTest() { return static_cast<double>(cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / static_cast<double>(cpu_clock_hz_); }
    std::uint64_t ChipClockHzForTest() const { return chip_clock_hz_; }

private:
    std::uint8_t CpuRead(std::uint16_t address);
    void CpuWrite(std::uint16_t address, std::uint8_t value);
    void SyncChip(std::uint64_t samples);
    void RunCpuTo(std::uint64_t targetCycles);
    void RunHeldInterrupt(std::uint64_t targetCycles);
    void UpdateChannelRouting();
    void RunBootWarmup();
    void ResetState();
    void RunHandshake();

    int handshake_stage_ = 0;
    std::vector<std::uint8_t> sub_rom_;
    std::vector<std::uint8_t> wave_rom_;
    DriverConfig driver_;
    Board board_;
    bool IsToypopFamily() const { return board_ == Board::Toypop || board_ == Board::Liblrabl; }
    std::uint64_t cpu_clock_hz_ = kCpuClockRate.hz;
    std::uint64_t chip_clock_hz_ = kChipClockRate.hz;
    std::uint64_t vblank_period_ticks_ = kVblankPeriodTicks;
    std::array<std::uint8_t, kSharedRamSize> shared_ram_{};

    DeviceManager device_manager_;
    MameDerivedM6809Adapter* cpu_ = nullptr;
    NamcoWsgDeviceAdapter* chip_ = nullptr;
    ClockConverter cpu_clock_converter_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t cpu_cycles_done_ = 0;
    std::uint64_t chip_samples_done_ = 0;
    std::uint64_t chip_block_end_samples_ = 0;
    std::uint64_t vblank_pulses_ = 0;
    std::uint64_t first_vblank_tick_ = kVblankPeriodTicks;
    bool irq_hold_pending_ = false;  // Toypop: the interrupt line is held until the CPU takes it
    bool irq_enabled_ = false;
    bool cpu_held_ = false;
    bool command_sent_since_reset_ = false;
    int repeated_offset_ = -1;
    std::uint8_t repeated_value_ = 0;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> chip_scratch_;
    RegisterObserver register_observer_;
};
