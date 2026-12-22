// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/model2.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "devices/cpu/m68000/mame_derived_m68000_adapter.h"
#include "devices/sega/model1/model1_machine.h"
#include "devices/sound/scsp/scsp_core.h"
#include "resource_resolver.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// The sound board of a Sega Model 2A, 2B or 2C game: a 68000 at 11.2896MHz (a quarter of the 45.1584MHz crystal) with 512KB of sound
// RAM shared with a YMF292-F (SCSP) at 22.5792MHz, a 512KB program ROM and up to 8MB of sample ROM that the 68000 reaches through its
// address bus (the 68000's program copies waveforms into the RAM, where the SCSP reads them). The SCSP's MIDI input receives the
// game's main processor's messages (the same MIDI-like messages as the Model 1 sound board takes: see Model1DriverConfig, which
// the <driver> element of the game XML fills in the same way). The main processor is not emulated: the Machine sends the bytes of a
// track one at a time at the MIDI rate (31250 baud).
//
// Time: one counter of 68000 cycles (11,289,600 a second); the SCSP makes one sample every 256 of them (44,100 a second), and the
// Machine runs the 68000 up to each sample so that the chip's timers and interrupts reach the CPU at the sample they fall on.
//
// Switching: a command sent after another one starts the board again from power-on (the driver has no command that silences every
// voice).
//
// LogicalChannels: the 32 slots of the SCSP (ids 0-31, "PCM 1" to "PCM 32") and the DSP's effects as a stereo pair (id 32 "DSP Left" and
// id 33 "DSP Right", hard panned to the left and the right output: the effect return keeps its left/right difference).
class Model2ScspMachine final : public IMachine {
public:
    static constexpr std::uint32_t kCpuHz = 11'289'600;
    static constexpr std::uint32_t kScspClockHz = 22'579'200;
    static constexpr std::uint32_t kCyclesPerSample = 256;   // 11,289,600 / 44,100
    static constexpr std::uint32_t kSlotCount = ScspCore::kSlotCount;
    static constexpr std::uint32_t kDspLeftChannel = kSlotCount;
    static constexpr std::uint32_t kDspRightChannel = kSlotCount + 1;
    static constexpr std::uint32_t kChannelCount = kSlotCount + 2;
    static constexpr std::uint32_t kRamSize = 0x80000;
    static constexpr std::uint32_t kProgramRomSize = 0x80000;
    static constexpr std::uint32_t kSampleRomSize = 0x800000;
    // One byte of the serial line (a start bit, eight data bits and a stop bit at 31250 baud).
    static constexpr std::uint64_t kByteCycles = 3613;
    // The routing gain of every channel (the SCSP's output goes to the two speakers at full level).
    static constexpr float kRoutingGain = 1.0f;

    Model2ScspMachine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> samples, Model1DriverConfig driver);
    ~Model2ScspMachine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override { return channels_; }
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;

    // ---- test and diagnostic observation points ----
    MameDerivedM68000Adapter& CpuForTest() { return *cpu_; }
    ScspCore& ScspForTest() { return *scsp_; }
    void QueueMidiByteAtForTest(std::uint64_t cycle, std::uint8_t value) { midi_queue_.push_back({cycle, value}); }
    void SendMidiBytesForTest(const std::vector<std::uint8_t>& bytes);
    // The bytes of the messages that have been sent and not yet taken by the board.
    std::vector<std::uint8_t> PendingMidiForTest() const {
        std::vector<std::uint8_t> bytes;
        for (std::size_t i = midi_position_; i < midi_queue_.size(); ++i) bytes.push_back(midi_queue_[i].value);
        return bytes;
    }
    std::uint64_t CyclesForTest() const { return cycles_; }
    // Called for every write of the 68000 to the SCSP's registers: the cycle, the register offset in bytes, the data and the mask of the
    // bytes written (as a 16-bit access: 0xFFFF for a word, 0xFF00 or 0x00FF for a byte).
    using ScspWriteObserver = std::function<void(std::uint64_t cycles, std::uint32_t offset, std::uint16_t data, std::uint16_t mask)>;
    void SetScspWriteObserverForTest(ScspWriteObserver observer) { scsp_observer_ = std::move(observer); }

private:
    void ResetState();
    void RunTo(std::uint64_t targetCycles);
    std::uint64_t AccessCycles() const { return block_base_ + cpu_->CyclesConsumedThisCall(); }
    void MakeSample();
    void UpdateInterruptLevel();
    void BuildMessage(const MusicCommand& command, std::vector<std::uint8_t>& out) const;
    void UpdateStereoRouting();

    std::uint8_t Read(std::uint32_t address);
    void Write(std::uint32_t address, std::uint8_t value);
    bool ReadWord(std::uint32_t address, std::uint16_t& value);
    bool WriteWord(std::uint32_t address, std::uint16_t value);
    void WriteScsp(std::uint32_t offset, std::uint16_t data, std::uint16_t mask);
    std::uint8_t SampleByte(std::uint32_t address) const;

    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> samples_;
    Model1DriverConfig driver_;
    std::vector<std::uint8_t> ram_;
    std::unique_ptr<MameDerivedM68000Adapter> cpu_;
    std::unique_ptr<ScspCore> scsp_;
    ClockConverter clock_converter_;
    std::array<bool, 8> irq_lines_{};

    struct MidiByte { std::uint64_t cycle; std::uint8_t value; };
    std::vector<MidiByte> midi_queue_;       // bytes waiting to be sent, in order, with the earliest cycle each can start
    std::size_t midi_position_ = 0;
    std::uint64_t next_byte_cycle_ = 0;      // when the line is free for the next byte

    std::uint64_t cycles_ = 0;
    std::uint64_t block_base_ = 0;
    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t samples_made_ = 0;
    bool command_sent_since_reset_ = false;
    std::uint32_t timers_started_ = 0;   // timers (bit per timer) that the instruction in progress started

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> scratch_;
    std::array<double, kChannelCount> block_left_{};
    std::array<double, kChannelCount> block_right_{};
    ScspWriteObserver scsp_observer_;
};

struct Model2ScspMachineInputs {
    std::vector<std::uint8_t> program;
    std::vector<std::uint8_t> samples;
    Model1DriverConfig driver;
};

// Builds the Machine's inputs from the resolved resources: "audiocpu" is the 68000's program ROM as it comes from the file (each
// 16-bit word byte-swapped), "smp0" to "smp3" the 2MB sample ROMs at 0, 0x200000, 0x400000 and 0x600000 of the sample space (each
// likewise byte-swapped, and left out when the game does not have it) and "driver_xml" the <driver> element. With no resources the
// inputs are empty (a Machine that cannot play).
Model2ScspMachineInputs AssembleModel2ScspMachineInputs(const MachineResources& resources);
