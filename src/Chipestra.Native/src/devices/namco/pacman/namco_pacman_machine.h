// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sound/namco_wsg/namco_wsg_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <string>
#include <vector>

// The sound hardware of the early Namco boards whose only processor is the game's own Z80 (Pac-Man, New Rally-X): the
// game program writes the registers of the three-voice waveform sound generator itself, from the sound variables it keeps
// in RAM. The Machine runs the game's program (no video: the video RAM is plain RAM) with the interrupt the video frame
// raises, and plays a track by putting that track's request value into the sound variable the game's own sound routine
// reads, as the game's program does when the event happens.
//
// MusicCommand::Value is the request's number: <driver><request command=".."> lists the RAM bytes (<ram addr value>) written. The start-up run of the game's program is done once; Reset() restores the state it left.
class NamcoPacmanMachine final : public IMachine {
public:
    enum class Board { Pacman, Rallyx };

    // 18.432MHz / 6 (the Z80) and / 6 / 32 (the sound generator).
    static constexpr ClockRate kCpuClockRate{3'072'000};
    static constexpr ClockRate kChipClockRate{96'000};
    static constexpr std::uint64_t kCpuCyclesPerChipClock = 32;
    // One video frame (60.606 Hz) in 192kHz ticks.
    static constexpr std::uint64_t kFrameTicks = 3168;
    // MusicCommand::Auxiliary bit (<track repeat="true">): the request byte is written again at every frame.
    static constexpr std::uint8_t kRepeatRequestBit = 0x20;
    // Auxiliary bit 7 marks a control track (the Music Stop).
    static constexpr std::uint8_t kControlTrackBit = 0x80;
    static constexpr std::uint64_t kBlockFrames = 256;

    struct RamByte {
        std::uint16_t address = 0;
        std::uint8_t value = 0;
    };
    // One track's request: the bytes the game's program would leave in its sound variables (<request command=".."><ram addr=".." value=".."/>...).
    struct Request {
        std::uint32_t command = 0;
        std::vector<RamByte> bytes;
        // <request hold_frames="..">: the number of frames after which the game's program clears the request again (0 = never).
        std::uint32_t holdFrames = 0;
    };
    struct DriverConfig {
        // <driver layout="..">: "sequential" (the program files follow one another in address order, the default) or "split"
        // (each file holds two halves: its first half goes to file index * 0x800, the second to 0x1000 + file index * 0x800).
        bool splitLayout = false;
        std::uint32_t warmupMs = 6000;  // <driver warmup_ms>: the start-up run before the first track
        // <driver><ram addr=".." value=".."/></driver>: bytes written into the game's RAM after the start-up run (for example the
        // game state in which the program does not clear the sound variables itself).
        std::vector<RamByte> initialBytes;
        std::vector<Request> requests;
    };
    // Parses <driver> and its <request> children; returns false (with a message) when something is not a number of the right range.
    static bool ParseDriverConfig(const std::string& driverXml, DriverConfig& out, std::string* error);

    // `program` is the main program image (0x4000 bytes, laid out by the caller), `wave_rom` the 256-byte waveform PROM.
    NamcoPacmanMachine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> wave_rom, DriverConfig driver, Board board);
    ~NamcoPacmanMachine() override;

    // Lays out the program files (prg[0] first) into one 0x4000-byte image as the board maps them.
    static std::vector<std::uint8_t> LayOutProgram(const std::vector<std::vector<std::uint8_t>>& files, bool splitLayout);

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test-only observation points.
    MameDerivedZ80Adapter& CpuForTest() { return *cpu_; }
    NamcoWsgDeviceAdapter& ChipForTest() { return *chip_; }
    std::uint8_t ReadRamForTest(std::uint16_t address) { return CpuRead(address); }
    void WriteRamForTest(std::uint16_t address, std::uint8_t value) { CpuWrite(address, value); }
    // Called for every write into the chip's register window: (offset, value).
    using RegisterObserver = std::function<void(std::uint16_t, std::uint8_t)>;
    void SetRegisterWriteObserverForTest(RegisterObserver observer) { register_observer_ = std::move(observer); }
    // Time of the machine in seconds (the frames of the video timing the CPU has been run through).
    double SecondsForTest() const { return static_cast<double>(run_ticks_) / static_cast<double>(kNativeRuntimeTickRateHz); }
    // The start-up run is skipped when `ms` is 0 (the program starts from its reset vector at the first Render()).
    void SetWarmupMsForTest(std::uint32_t ms) { driver_.warmupMs = ms; }

private:
    std::uint8_t CpuRead(std::uint16_t address);
    void CpuWrite(std::uint16_t address, std::uint8_t value);
    void LatchWrite(unsigned output, std::uint8_t value);
    void SyncChip(std::uint64_t samples);
    void RunCpuTo(std::uint64_t targetCycles);
    void RunBlock(std::uint64_t endTick);
    void UpdateChannelRouting();
    void RunBootWarmup();
    void PowerOn();
    void CaptureSnapshot();
    void RestoreSnapshot();

    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> wave_rom_;
    DriverConfig driver_;
    Board board_;
    std::uint16_t vblank_tick_ = 0;  // tick inside the frame at which the vertical blank (and the interrupt) starts

    std::array<std::uint8_t, 0x2000> ram_{};

    DeviceManager device_manager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    NamcoWsgDeviceAdapter* chip_ = nullptr;
    ClockConverter cpu_clock_converter_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t cpu_cycles_done_ = 0;
    std::uint64_t chip_samples_done_ = 0;
    std::uint64_t chip_block_end_samples_ = 0;
    std::uint64_t next_frame_tick_ = 0;  // start of the frame whose interrupt comes next
    std::uint64_t run_ticks_ = 0;        // ticks the CPU has been run to
    bool irq_enabled_ = false;
    std::uint8_t irq_vector_ = 0;
    std::vector<std::pair<int, std::uint8_t>> repeated_;  // RAM indexes and values written again at every frame
    std::uint32_t hold_frames_left_ = 0;                  // frames until the request is cleared (0 = not counting)
    std::vector<std::pair<int, std::uint8_t>> hold_end_;  // RAM indexes and the values they get back when the request is cleared
    bool command_sent_since_reset_ = false;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> chip_scratch_;
    // Rally-X: the board mixes the sound into a one-pole low-pass (R28 and C28 at the amplifier input); one state per voice.
    std::array<float, 8> output_filter_state_{};
    RegisterObserver register_observer_;

    // The state after the start-up run.
    struct Snapshot {
        bool valid = false;
        MameDerivedZ80Adapter::SavedState cpu;
        std::array<std::uint8_t, 0x2000> ram{};
        std::uint64_t cumulative_ticks = 0, cpu_cycles_done = 0, chip_samples_done = 0, chip_block_end_samples = 0;
        std::uint64_t next_frame_tick = 0, run_ticks = 0;
        bool irq_enabled = false;
        std::uint8_t irq_vector = 0;
    };
    Snapshot snapshot_;
};
