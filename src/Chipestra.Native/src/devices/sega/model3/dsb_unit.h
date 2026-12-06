// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/dsbz80.cpp and src/mame/sega/dsb2.cpp); see THIRD-PARTY-NOTICES.md.
#pragma once

#include "devices/cpu/m68000/mame_derived_m68000_adapter.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sound/i8251/i8251_uart.h"
#include "devices/sound/mpeg_audio/mpeg_audio.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// A Sega digital sound board (DSB): a small processor that receives the main board's serial bytes (the same MIDI-like messages as the
// board's SCSP driver takes) and plays an MPEG audio layer 2 stream out of a ROM at 32,000 samples a second. The Machine keeps one time:
// the cycles of the sound 68000 of the main sound board (11,289,600 a second); a DSB converts them to its own processor's cycles.
class DsbUnit {
public:
    static constexpr std::uint32_t kOutputRate = 32000;
    static constexpr std::uint64_t kBoardHz = 11'289'600;

    virtual ~DsbUnit() = default;

    // Starts the board again from power-on. The time of the next RunTo() starts from 0.
    void Reset();
    // A byte arrived on the serial line at the current time.
    void Receive(std::uint8_t value) { ReceiveByte(value); }
    // Runs the board up to `boardCycles` and makes the samples that fall before that time.
    void RunTo(std::uint64_t boardCycles);

    // The samples made since the last call of TakeSamples(), in [-1, 1].
    std::vector<float>& Left() { return left_; }
    std::vector<float>& Right() { return right_; }

    // true while the MPEG decoder has a stream to play.
    virtual bool Playing() const = 0;

    // Diagnostic: called with the output sample index, an event name and two values when the firmware starts, ends or latches a stream
    // and when the decoder goes back to a loop start.
    using TraceFn = std::function<void(std::uint64_t sample, const char* event, std::uint32_t a, std::uint32_t b)>;
    void SetTraceForTest(TraceFn trace) { trace_ = std::move(trace); }

protected:
    void Trace(const char* event, std::uint32_t a = 0, std::uint32_t b = 0) const {
        if (trace_) trace_(samples_made_, event, a, b);
    }
    TraceFn trace_;
    int last_rate_ = 0;
    int last_channels_ = 0;
    virtual void ResetBoard() = 0;
    virtual void ReceiveByte(std::uint8_t value) = 0;
    // Runs the processor up to the given time of the main sound board.
    virtual void RunCpuTo(std::uint64_t boardCycles) = 0;
    // The next output sample; false when the decoder has nothing to play (silence).
    virtual bool NextSample(float& left, float& right) = 0;

    std::uint64_t samples_made_ = 0;
    std::vector<float> left_;
    std::vector<float> right_;
};

// The decoder and its output buffer, as MAME's two DSB devices use them.
struct MpegOutput {
    explicit MpegOutput(const std::uint8_t* rom) : decoder(rom, mpeg_audio::L2, false, 0) {}
    void Clear() {
        audio_pos = 0;
        audio_avail = 0;
        buffer.fill(0);
        decoder.clear();
    }
    mpeg_audio decoder;
    std::array<std::int16_t, 1152 * 2> buffer{};
    int audio_pos = 0;
    int audio_avail = 0;
};

// The first digital sound board (Sega Z80 DSB): a Z80 at 4MHz with 32KB of program ROM and 32KB of RAM, a UART and the MPEG decoder's
// registers on the I/O ports. Used with the Model 3 game Scud Race.
class Dsb1Unit final : public DsbUnit {
public:
    static constexpr std::uint64_t kCpuHz = 4'000'000;
    // `program`: the Z80's ROM (its first 32KB are visible); `mpeg`: the decoder's ROM.
    Dsb1Unit(std::vector<std::uint8_t> program, std::vector<std::uint8_t> mpeg);

    bool Playing() const override { return state_ != 0; }
    MameDerivedZ80Adapter& CpuForTest() { return *cpu_; }

protected:
    void ResetBoard() override;
    void ReceiveByte(std::uint8_t value) override;
    void RunCpuTo(std::uint64_t boardCycles) override;
    bool NextSample(float& left, float& right) override;

private:
    std::uint8_t ReadMemory(std::uint16_t address);
    void WriteMemory(std::uint16_t address, std::uint8_t value);
    std::uint8_t ReadPort(std::uint8_t port);
    void WritePort(std::uint8_t port, std::uint8_t value);
    void UpdateIrq();

    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> mpeg_rom_;
    std::vector<std::uint8_t> ram_;
    std::unique_ptr<MameDerivedZ80Adapter> cpu_;
    MpegOutput output_;
    I8251Uart uart_;
    std::uint64_t cpu_cycles_ = 0;

    std::uint32_t mp_start_ = 0, mp_end_ = 0, lp_start_ = 0, lp_end_ = 0, start_ = 0, end_ = 0;
    int mp_pos_ = 0;
    std::uint8_t mp_vol_ = 0x7F;
    std::uint8_t mp_pan_ = 0;
    std::uint8_t state_ = 0;
};

// The second digital sound board (Sega 68000 DSB): a 68000 at 8MHz with 128KB of program ROM and 128KB of RAM, a UART, a 1kHz timer
// interrupt and a command FIFO for the MPEG decoder. Used with Sega Rally 2 and Daytona USA 2.
class Dsb2Unit final : public DsbUnit {
public:
    static constexpr std::uint64_t kCpuHz = 8'000'000;
    Dsb2Unit(std::vector<std::uint8_t> program, std::vector<std::uint8_t> mpeg);

    bool Playing() const override { return playing_; }
    MameDerivedM68000Adapter& CpuForTest() { return *cpu_; }

protected:
    void ResetBoard() override;
    void ReceiveByte(std::uint8_t value) override;
    void RunCpuTo(std::uint64_t boardCycles) override;
    bool NextSample(float& left, float& right) override;

private:
    enum class Command { Idle, StartHi, StartMid, StartLo, EndHi, EndMid, EndLo, GainValue };
    std::uint8_t Read(std::uint32_t address);
    void Write(std::uint32_t address, std::uint8_t value);
    void FifoWrite(std::uint8_t data);
    void UpdateIrq();

    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> mpeg_rom_;
    std::vector<std::uint8_t> ram_;
    std::unique_ptr<MameDerivedM68000Adapter> cpu_;
    MpegOutput output_;
    I8251Uart uart_;
    std::uint64_t cpu_cycles_ = 0;
    std::uint64_t timer_ticks_ = 0;
    bool irq2_pending_ = false;

    Command command_ = Command::Idle;
    std::uint32_t mp_start_ = 0, mp_end_ = 0, start_ = 0, end_ = 0;
    // Where the stream goes back to at its end: the start address the firmware writes after the play command.
    std::uint32_t lp_start_ = 0;
    bool loop_ = false;
    int mp_pos_ = 0;
    // The sixteen output gains the board's firmware writes before each stream (opcodes 0xA0-0xA7 and 0xB0-0xB7, each followed by a
    // value byte). B is the left output and A the right one; the register number is input (bit 0: left or right channel of the
    // stream) + 2 * player (bit 1) + 4 * output set (bit 2: two speaker pairs).
    std::uint8_t gain_[2][8] = {};
    std::uint8_t pending_gain_ = 0;
    std::uint8_t player_ = 0;
    bool playing_ = false;
};
