// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "devices/cpu/mb88xx/mame_derived_mb88xx_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// The Namco custom chips that are Fujitsu MB8843/MB8844 microcontrollers with a mask ROM of 1 KB (51XX, 52XX, 53XX, 54XX).
// Each chip runs its own ROM on MameDerivedMb88xxAdapter; the board's 06XX chip drives it through ChipSelect() (the
// interrupt pin) and Write()/Read() (the data bus). The input clock of all four chips is 1.536 MHz and the cores divide it
// by 6, so the machine cycle is 256 kHz.
//
// Time: RunTo() takes the board's main-CPU cycles (3.072 MHz), one machine cycle is 12 of them.
class NamcoCustomMcu {
public:
    static constexpr std::uint64_t kCpuCyclesPerMcuCycle = 12;

    NamcoCustomMcu(std::vector<std::uint8_t> rom);
    virtual ~NamcoCustomMcu() = default;

    // The board's reset latch output: `run` true lets the chip run (the reset input is active low).
    void SetRun(bool run);
    // The 06XX chip select: asserts or clears the interrupt pin.
    void ChipSelect(bool asserted);
    // Runs the chip up to the board time `cpuCycles`.
    void RunTo(std::uint64_t cpuCycles);
    // Power-on state; the chip is held in reset until SetRun(true).
    void PowerOn();

    struct SavedState {
        MameDerivedMb88xxAdapter::SavedState cpu;
        std::uint64_t mcuCyclesDone = 0;
        bool running = false;
        std::array<std::uint32_t, 2> extra{};
    };
    SavedState Save() const;
    void Restore(const SavedState& state);

    // The board time (main-CPU cycles) the chip has run to: the time of the instruction being executed.
    std::uint64_t LocalCpuCycles() const { return mcuCyclesDone_ * kCpuCyclesPerMcuCycle; }

    MameDerivedMb88xxAdapter& Cpu() { return cpu_; }
    const MameDerivedMb88xxAdapter& Cpu() const { return cpu_; }

protected:
    // The chip's own latches (command, address, port O ...), saved with the execution state.
    virtual void SaveExtra(std::array<std::uint32_t, 2>&) const {}
    virtual void RestoreExtra(const std::array<std::uint32_t, 2>&) {}
    MameDerivedMb88xxAdapter cpu_;
    std::uint64_t mcuCyclesDone_ = 0;
    bool running_ = false;
};

// 54XX: three four-bit sound outputs (noise: explosions, tire screech). The command byte is latched by the 06XX write;
// K holds its high nibble and R0 its low nibble. The outputs are O low nibble (output 0), O high nibble (output 1) and R1
// (output 2); `out` receives (output number, 4-bit value) for every write.
class Namco54xx final : public NamcoCustomMcu {
public:
    using OutputFn = std::function<void(int output, std::uint8_t value)>;
    Namco54xx(std::vector<std::uint8_t> rom, OutputFn out);

    void Write(std::uint8_t command) { latchedCommand_ = command; }
    void PowerOn();

private:
    void SaveExtra(std::array<std::uint32_t, 2>& e) const override { e[0] = latchedCommand_; }
    void RestoreExtra(const std::array<std::uint32_t, 2>& e) override { latchedCommand_ = static_cast<std::uint8_t>(e[0]); }
    std::uint8_t latchedCommand_ = 0;
    OutputFn out_;
};

// 52XX: sampled voice player. K holds the command (the sample number, 0 = none); the chip reads the sample ROM through R0
// and R1 (the low and the high nibble of the byte at the address it sets with R2, R3 and O) and puts the four-bit sample on P.
class Namco52xx final : public NamcoCustomMcu {
public:
    using OutputFn = std::function<void(std::uint8_t value)>;
    using RomReadFn = std::function<std::uint8_t(std::uint16_t address)>;
    Namco52xx(std::vector<std::uint8_t> rom, RomReadFn romRead, OutputFn out);

    void Write(std::uint8_t command) { latchedCommand_ = command & 0x0f; }
    void PowerOn();
    // The level of the SI pin (+5V on Pole Position, ground on the Galaga family boards).
    void SetSiLevel(std::uint8_t level) { siLevel_ = level; }

private:
    std::uint8_t siLevel_ = 1;
    void SaveExtra(std::array<std::uint32_t, 2>& e) const override { e[0] = latchedCommand_; e[1] = address_; }
    void RestoreExtra(const std::array<std::uint32_t, 2>& e) override { latchedCommand_ = static_cast<std::uint8_t>(e[0]); address_ = static_cast<std::uint16_t>(e[1]); }
    std::uint8_t latchedCommand_ = 0;
    std::uint16_t address_ = 0;
    RomReadFn romRead_;
    OutputFn out_;
};

// 51XX: input multiplexer (coins, start, dip switches). K holds the R/W line (bit 3) and the low three bits of the data
// the 06XX wrote; R0..R3 read the board's input nibbles; O is the byte the 06XX reads; P is the coin counter output.
class Namco51xx final : public NamcoCustomMcu {
public:
    using InputFn = std::function<std::uint8_t()>;
    using OutputFn = std::function<void(std::uint8_t value)>;
    Namco51xx(std::vector<std::uint8_t> rom, std::array<InputFn, 4> inputs, OutputFn out);

    void SetReadMode(bool read) { rw_ = read ? 1 : 0; }
    void Write(std::uint8_t data) { portO_ = data; }
    std::uint8_t Read() const { return portO_; }
    // The picture's vertical blank: the timer input counts the falling edge at its start.
    void VBlank(bool blanking);
    void PowerOn();

private:
    void SaveExtra(std::array<std::uint32_t, 2>& e) const override { e[0] = portO_; e[1] = rw_; }
    void RestoreExtra(const std::array<std::uint32_t, 2>& e) override { portO_ = static_cast<std::uint8_t>(e[0]); rw_ = static_cast<std::uint8_t>(e[1]); }
    std::uint8_t portO_ = 0;
    std::uint8_t rw_ = 0;
    std::array<InputFn, 4> inputs_;
    OutputFn out_;
};

// 53XX: the steering and dip switch reader of Pole Position (K is wired to 0). Read() returns the byte the chip
// left on O.
class Namco53xx final : public NamcoCustomMcu {
public:
    using InputFn = std::function<std::uint8_t()>;
    Namco53xx(std::vector<std::uint8_t> rom, std::array<InputFn, 4> inputs);

    std::uint8_t Read() const { return portO_; }
    void PowerOn();

private:
    void SaveExtra(std::array<std::uint32_t, 2>& e) const override { e[0] = portO_; }
    void RestoreExtra(const std::array<std::uint32_t, 2>& e) override { portO_ = static_cast<std::uint8_t>(e[0]); }
    std::uint8_t portO_ = 0;
    std::array<InputFn, 4> inputs_;
};
