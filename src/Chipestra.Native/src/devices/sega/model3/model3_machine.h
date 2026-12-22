// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/model3.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "devices/cpu/m68000/mame_derived_m68000_adapter.h"
#include "devices/sega/model1/model1_machine.h"
#include "devices/sega/model3/dsb_unit.h"
#include "devices/sound/scsp/scsp_core.h"
#include "resource_resolver.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Which digital sound board (MPEG music) a Model 3 game has, if any.
enum class Model3Dsb { None, Z80, M68k };

// The sound board of a Sega Model 3 game: a 68000 at 11.2896MHz (a quarter of the 45.1584MHz crystal) with two YMF292-F (SCSP) chips at
// 22.5792MHz, each with 512KB of sound RAM, a 512KB program ROM and up to 16MB of sample ROM that the 68000 reaches through its address
// bus (the 68000's program copies waveforms into the RAMs, where the SCSPs read them; a latch at 0x400000 chooses the 8MB half of a
// 16MB sample ROM that the upper windows show). The first SCSP's MIDI input receives the messages of the game's main processor (the
// same MIDI-like messages as the Model 1 and Model 2 sound boards take: see Model1DriverConfig, which the <driver> element of the game
// XML fills in the same way). The main processor is not emulated: the Machine sends the bytes of a track one at a time at the MIDI
// rate (31250 baud), to the SCSP and to the digital sound board, which listens to the same line.
//
// Time: one counter of 68000 cycles (11,289,600 a second); each SCSP makes one sample every 256 of them (44,100 a second), and the
// Machine runs the 68000 up to each sample so that the chips' timers and interrupts reach the CPU at the sample they fall on. A digital
// sound board runs on the same counter (converted to its own processor's clock) and makes its 32,000 samples a second.
//
// Switching: a command sent after another one starts the board again from power-on (the driver has no command that silences every
// voice).
//
// LogicalChannels: the 32 slots of each SCSP ("PCM 1" to "PCM 32" of "YMF292-F #1" and "#2", ids 0-63), the two chips' DSPs as stereo pairs
// ("DSP Left" and "DSP Right", hard panned to the left and the right output; ids 64-65 for the first chip and 66-67 for the second) and,
// with a digital sound board, its MPEG decoder's left and right outputs (ids 68 and 69).
class Model3Machine final : public IMachine {
public:
    static constexpr std::uint32_t kCpuHz = 11'289'600;
    static constexpr std::uint32_t kScspClockHz = 22'579'200;
    static constexpr std::uint32_t kCyclesPerSample = 256;   // 11,289,600 / 44,100
    static constexpr std::uint32_t kSlotCount = ScspCore::kSlotCount;
    static constexpr std::uint32_t kScspCount = 2;
    static constexpr std::uint32_t kDspBase = kSlotCount * kScspCount;
    static constexpr std::uint32_t kMpegBase = kDspBase + 2 * kScspCount;
    static constexpr std::uint32_t kScspChannelCount = kMpegBase;
    static constexpr std::uint32_t kRamSize = 0x80000;
    static constexpr std::uint32_t kProgramRomSize = 0x80000;
    static constexpr std::uint32_t kSampleBankSize = 0x400000;
    // One byte of the serial line (a start bit, eight data bits and a stop bit at 31250 baud).
    static constexpr std::uint64_t kByteCycles = 3613;
    // The routing gain of every channel (the chips' outputs go to the two speakers at full level, as does the MPEG decoder's).
    static constexpr float kRoutingGain = 1.0f;

    Model3Machine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> samples, Model1DriverConfig driver, Model3Dsb dsbKind,
                  std::vector<std::uint8_t> dsbProgram, std::vector<std::uint8_t> mpegRom);
    ~Model3Machine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override { return channels_; }
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;

    // ---- test and diagnostic observation points ----
    MameDerivedM68000Adapter& CpuForTest() { return *cpu_; }
    ScspCore& ScspForTest(std::uint32_t index) { return *scsp_[index]; }
    DsbUnit* DsbForTest() { return dsb_.get(); }
    void QueueMidiByteAtForTest(std::uint64_t cycle, std::uint8_t value) { midi_queue_.push_back({cycle, value}); }
    void SendMidiBytesForTest(const std::vector<std::uint8_t>& bytes);
    // The bytes of the messages that have been sent and not yet taken by the board.
    std::vector<std::uint8_t> PendingMidiForTest() const {
        std::vector<std::uint8_t> bytes;
        for (std::size_t i = midi_position_; i < midi_queue_.size(); ++i) bytes.push_back(midi_queue_[i].value);
        return bytes;
    }
    std::uint64_t CyclesForTest() const { return cycles_; }
    std::uint32_t SampleBankLowForTest() const { return sample_bank_low_ ? 1u : 0u; }
    // Called for every write of the 68000 to a SCSP's registers: the chip (0 or 1), the cycle, the register offset in bytes, the data
    // and the mask of the bytes written (as a 16-bit access: 0xFFFF for a word, 0xFF00 or 0x00FF for a byte).
    using ScspWriteObserver = std::function<void(std::uint32_t chip, std::uint64_t cycles, std::uint32_t offset, std::uint16_t data, std::uint16_t mask)>;
    void SetScspWriteObserverForTest(ScspWriteObserver observer) { scsp_observer_ = std::move(observer); }

private:
    void ResetState();
    void RunTo(std::uint64_t targetCycles);
    std::uint64_t AccessCycles() const { return block_base_ + cpu_->CyclesConsumedThisCall(); }
    void MakeSample();
    void UpdateInterruptLevel();
    void BuildMessage(const MusicCommand& command, std::vector<std::uint8_t>& out) const;
    void UpdateStereoRouting();
    void TakeDsbSamples();

    std::uint8_t Read(std::uint32_t address);
    void Write(std::uint32_t address, std::uint8_t value);
    bool ReadWord(std::uint32_t address, std::uint16_t& value);
    bool WriteWord(std::uint32_t address, std::uint16_t value);
    void WriteScsp(std::uint32_t chip, std::uint32_t offset, std::uint16_t data, std::uint16_t mask);
    std::uint8_t SampleByte(std::uint32_t address) const;

    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> samples_;
    Model1DriverConfig driver_;
    Model3Dsb dsb_kind_;
    std::vector<std::uint8_t> dsb_program_;
    std::vector<std::uint8_t> mpeg_rom_;
    std::array<std::vector<std::uint8_t>, kScspCount> ram_;
    std::unique_ptr<MameDerivedM68000Adapter> cpu_;
    std::array<std::unique_ptr<ScspCore>, kScspCount> scsp_;
    std::unique_ptr<DsbUnit> dsb_;
    ClockConverter clock_converter_;
    std::array<bool, 8> irq_lines_{};
    bool sample_bank_low_ = true;   // the 0x400000 latch's bit 5: the upper windows show the 0x200000 and 0x600000 parts of the samples

    struct MidiByte { std::uint64_t cycle; std::uint8_t value; };
    std::vector<MidiByte> midi_queue_;       // bytes waiting to be sent, in order, with the earliest cycle each can start
    std::size_t midi_position_ = 0;
    std::uint64_t next_byte_cycle_ = 0;      // when the line is free for the next byte

    std::uint64_t cycles_ = 0;
    std::uint64_t block_base_ = 0;
    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t samples_made_ = 0;
    bool command_sent_since_reset_ = false;
    std::uint32_t timers_started_ = 0;   // timers (bit per timer) of the first SCSP that the instruction in progress started

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> scratch_;
    std::array<double, kScspChannelCount> block_left_{};
    std::array<double, kScspChannelCount> block_right_{};
    ScspWriteObserver scsp_observer_;
};

struct Model3MachineInputs {
    std::vector<std::uint8_t> program;
    std::vector<std::uint8_t> samples;
    Model1DriverConfig driver;
    std::vector<std::uint8_t> dsbProgram;
    std::vector<std::uint8_t> mpegRom;
};

// Builds the Machine's inputs from the resolved resources: "audiocpu" is the 68000's program ROM as it comes from the file (each 16-bit
// word byte-swapped), "smp0" to "smp3" the 4MB sample ROMs at 0, 0x400000, 0x800000 and 0xC00000 of the sample space (each likewise
// byte-swapped, and left out when the game does not have it), "driver_xml" the <driver> element and, for a game with a digital sound
// board, "dsbcpu" (the board's program ROM; byte-swapped for the 68000 board, as it comes for the Z80 board) and "mpeg0" to "mpeg3" (the
// MPEG ROMs, one after the other). With no resources the inputs are empty (a Machine that cannot play).
Model3MachineInputs AssembleModel3MachineInputs(const MachineResources& resources, Model3Dsb dsbKind);
