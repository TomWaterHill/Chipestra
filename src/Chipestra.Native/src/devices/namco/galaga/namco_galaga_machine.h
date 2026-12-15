// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/namco/custom/namco_custom_mcus.h"
#include "devices/sound/namco_wsg/namco_wsg_device_adapter.h"
#include "devices/sound/polepos/polepos_sound_circuits.h"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// The sound hardware of the Namco boards of the Galaga family (Dig Dug, ...): the third Z80 (the sound CPU) runs the sound
// program from its own ROM and writes the voice registers of the three-voice waveform sound generator. It shares an 8KB
// RAM window (0x8000-0x9FFF) with the main CPU, which leaves the sound requests there. The main CPU is not emulated:
// SendCommand() writes the request byte the game's main CPU would write.
//
// The sound CPU is interrupted by an NMI twice per video frame (scanlines 64 and 192) as long as its program has enabled it
// through the board's LS259 latch (output 2, active low), which the sound program toggles by itself.
//
// MusicCommand::Value is the request's index: the request byte sits at <driver ram_base> + Value in the shared RAM, and
// the game's main CPU writes the track's number there (the low four bits of Auxiliary, 0 meaning 1). The bytes the main
// CPU keeps in RAM for the sound program (<ram addr value>) are set at power-on.
class NamcoGalagaMachine final : public IMachine {
public:
    enum class Board { Digdug, Bosco, Xevious };
    // The first and last address of the shared RAM the sound CPU sees (Dig Dug: 0x8000-0x9FFF; Bosconian: 0x7800-0x9FFF;
    // Xevious: 0x8000-0xA7FF).
    static constexpr std::uint16_t RamStartOf(Board board) { return board == Board::Bosco ? 0x7800 : 0x8000; }
    static constexpr std::uint16_t RamEndOf(Board board) { return board == Board::Xevious ? 0xA7FF : 0x9FFF; }

    // 18.432MHz / 6 (the sound CPU) and / 6 / 32 (the sound generator).
    static constexpr ClockRate kCpuClockRate{3'072'000};
    static constexpr ClockRate kChipClockRate{96'000};
    static constexpr std::uint64_t kCpuCyclesPerChipClock = 32;
    // One video frame (60.606 Hz) in 192kHz ticks, and the ticks of the two NMIs inside it (scanlines 64 and 192 of 264).
    static constexpr std::uint64_t kFrameTicks = 3168;
    static constexpr std::uint64_t kFirstNmiTick = 768;
    static constexpr std::uint64_t kSecondNmiTick = 2304;
    static constexpr std::uint32_t kRamBase = 0x8000;
    static constexpr std::size_t kRamSize = 0x2800;
    static constexpr std::size_t kWaveRomSize = 0x100;
    // MusicCommand::Auxiliary bit (<track repeat="true">): the request byte is written again at every frame.
    static constexpr std::uint8_t kRepeatRequestBit = 0x20;
    // Auxiliary bit 7 marks a control track (the Music Stop).
    static constexpr std::uint8_t kControlTrackBit = 0x80;

    static constexpr std::uint64_t kBootWarmupFrames = 192'000ull;  // 1.0 s
    static constexpr std::uint64_t kBlockFrames = 256;

    struct RamByte {
        std::uint16_t address = 0;
        std::uint8_t value = 0;
    };
    // Bytes the game's processors send to one of the custom chips through the board's 06XX (chip 54: the noise generator,
    // chip 52: the voice player).
    struct McuBytes {
        int chip = 54;
        std::vector<std::uint8_t> bytes;
    };
    // <request command="N"><ram addr value/><mcu chip bytes/></request>: what the game does when an event happens.
    struct Request {
        std::uint8_t command = 0;
        std::vector<RamByte> ram;
        std::vector<McuBytes> mcu;
    };
    struct DriverConfig {
        std::uint32_t ramBase = 0;         // <driver ram_base>: the address of request index 0
        std::vector<RamByte> initialBytes; // <ram addr value> children
        std::vector<McuBytes> mcuInit;     // <mcu chip bytes> children: sent to the chips at power-on
        std::vector<Request> requests;     // <request> children (a track whose command is not a plain request index)
    };
    // The custom chips of the boards that have them: the mask ROMs, the 52XX's voice ROM (up to 0x3000 bytes).
    struct McuRoms {
        std::vector<std::uint8_t> mcu52, mcu54, voice;
    };
    // Parses <driver ram_base> and its <ram addr value> children; returns false (with a message) when something is not a
    // number of the right range.
    static bool ParseDriverConfig(const std::string& driverXml, DriverConfig& out, std::string* error, Board board = Board::Digdug);

    NamcoGalagaMachine(std::vector<std::uint8_t> sound_rom, std::vector<std::uint8_t> wave_rom, DriverConfig driver, Board board = Board::Digdug, McuRoms mcus = {});
    ~NamcoGalagaMachine() override;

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
    std::uint8_t ReadRamForTest(std::uint16_t address) const { return ram_[static_cast<std::size_t>(address - RamStartOf(board_)) % kRamSize]; }
    // Writes a byte into the shared RAM as the main CPU does.
    void MainWriteForTest(std::uint16_t address, std::uint8_t value) { ram_[static_cast<std::size_t>(address - RamStartOf(board_)) % kRamSize] = value; }
    // The main CPU's write to the board's latch (address 0x6820-0x6827).
    void MainLatchWriteForTest(std::uint16_t address, std::uint8_t value) { LatchWrite(address & 7, value); }
    // Back to the power-on state with no start-up run (the sound CPU is not started: call SetSoundCpuResetForTest(false)).
    void PowerOnWithoutWarmupForTest() { ResetState(); channels_registered_ = false; }
    // Holds the sound CPU in reset (true) or releases it (false: it restarts at its reset vector, RAM and chip keep their state).
    void SetSoundCpuResetForTest(bool held);
    // The start-up handshake the main CPU performs (answering the sound program's ROM check) is on by default; a replay of
    // recorded main CPU writes turns it off.
    void SetHandshakeForTest(bool enabled) { handshake_ = enabled; }
    // Shifts the NMI schedule earlier by `ticks` (the video frame's start lies that far before tick 0), so a run that starts
    // in the middle of a frame can follow a recording.
    void SetFramePhaseTicksForTest(std::uint64_t ticks) { phase_ticks_ = ticks; }
    // Called for every sound CPU write into the chip's register window: (offset, value).
    using RegisterObserver = std::function<void(std::uint16_t, std::uint8_t)>;
    void SetRegisterWriteObserverForTest(RegisterObserver observer) { register_observer_ = std::move(observer); }
    // Sends one byte to the 54XX or 52XX at the sound CPU's cycle `cycle` (select, write, deselect), as the 06XX does.
    void ScheduleMcuBurstForTest(int chip, const std::vector<std::pair<std::uint64_t, std::uint8_t>>& writes);
    Namco54xx* Mcu54ForTest() { return mcu54_.get(); }
    std::uint64_t CpuCyclesDoneForTest() const { return cpu_cycles_done_; }
    double CpuSecondsForTest() { return static_cast<double>(cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / static_cast<double>(kCpuClockRate.hz); }

private:
    std::uint8_t CpuRead(std::uint16_t address);
    void CpuWrite(std::uint16_t address, std::uint8_t value);
    void LatchWrite(unsigned output, std::uint8_t value);
    void SyncChip(std::uint64_t samples);
    void RunCpuTo(std::uint64_t targetCycles);
    void RunBlock(std::uint64_t endTick);
    void UpdateChannelRouting();
    void RunBootWarmup();
    void ResetState();
    void ApplyInitialBytes();
    void SyncDiscrete(std::uint64_t cycles);
    void RunMcuPairTo(std::uint64_t cycles);
    void RunMcusTo(std::uint64_t cycles);
    void QueueMcuBytes(const McuBytes& bytes, std::uint64_t startCycle, std::uint64_t spacing);
    const Request* FindRequest(std::uint8_t command) const;

    std::vector<std::uint8_t> sound_rom_;
    std::vector<std::uint8_t> wave_rom_;
    DriverConfig driver_;
    McuRoms mcu_roms_;
    Board board_;
    std::uint16_t ram_start_ = 0x8000;
    std::uint16_t ram_end_ = 0x9FFF;
    std::array<std::uint8_t, kRamSize> ram_{};

    DeviceManager device_manager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    NamcoWsgDeviceAdapter* chip_ = nullptr;
    ClockConverter cpu_clock_converter_;

    // The 54XX and 52XX with the board's discrete circuit (absent when the ROMs are not given).
    struct McuEvent {
        std::uint64_t cycle = 0;
        int chip = 54;
        enum class Kind { SelectOn, Write, SelectOff } kind = Kind::Write;
        std::uint8_t value = 0;
    };
    std::unique_ptr<Namco54xx> mcu54_;
    std::unique_ptr<Namco52xx> mcu52_;
    std::unique_ptr<polepos_circuits::DiscreteCircuit> discrete_;
    std::deque<McuEvent> mcu_events_;
    std::uint64_t discrete_done_ = 0;
    std::uint64_t mcu_cycles_done_ = 0;
    std::array<std::vector<float>, 4> discrete_scratch_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t cpu_cycles_done_ = 0;
    std::uint64_t chip_samples_done_ = 0;
    std::uint64_t chip_block_end_samples_ = 0;
    std::uint64_t next_frame_tick_ = 0;  // start of the frame whose NMIs come next
    int next_nmi_in_frame_ = 0;          // 0: the first NMI of the frame is next, 1: the second
    bool handshake_ = true;
    std::uint64_t phase_ticks_ = 0;
    std::uint64_t run_ticks_ = 0;        // ticks the sound CPU has been run to
    bool nmi_enabled_ = false;           // the latch's output 2 is low
    bool cpu_held_ = false;
    bool command_sent_since_reset_ = false;
    int repeated_address_ = -1;
    std::uint8_t repeated_value_ = 0;
    std::vector<RamByte> repeated_list_;
    std::uint64_t repeat_frames_ = 0;

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> chip_scratch_;
    RegisterObserver register_observer_;
};
