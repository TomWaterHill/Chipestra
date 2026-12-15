// license:BSD-3-Clause
// copyright-holders:Ernesto Corvi
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/cpu/mb88xx/mb88xx.cpp
//   src/devices/cpu/mb88xx/mb88xx.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#pragma once

#include "device_manager.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// Fujitsu MB88xx 4-bit microcontroller (MB8841..MB8844, MB88201/2) with an internal program ROM, ported from MAME's
// mb88_cpu_device. All port accesses go through callbacks; no MAME type appears here.
//
// One machine cycle is 6 input clocks. Execute() takes machine cycles; Chipestra's Machines convert time to cycles.
class MameDerivedMb88xxAdapter final : public IDevice {
public:
    // Address width of the program ROM and of the data RAM in bits (MB8843/MB8844: 10 and 6; MB8841/MB8842: 11 and 7).
    struct Config {
        int programBits = 10;
        int dataBits = 6;
    };

    explicit MameDerivedMb88xxAdapter(Config config = Config{});

    // The internal program ROM (up to 1 << programBits bytes; missing bytes read as 0).
    void SetProgram(std::vector<std::uint8_t> program);

    using ReadFn = std::function<std::uint8_t()>;
    using WriteFn = std::function<void(std::uint8_t value)>;
    // Output port O: `value` is the 8-bit PLA output, `mask` is 0x0f (low nibble written) or 0xf0 (high nibble written).
    using WriteOFn = std::function<void(std::uint8_t value, std::uint8_t mask)>;

    void SetReadK(ReadFn fn) { readK_ = std::move(fn); }
    void SetWriteO(WriteOFn fn) { writeO_ = std::move(fn); }
    void SetWriteP(WriteFn fn) { writeP_ = std::move(fn); }
    void SetReadR(int port, ReadFn fn) { readR_[port & 3] = std::move(fn); }
    void SetWriteR(int port, WriteFn fn) { writeR_[port & 3] = std::move(fn); }
    void SetReadSi(ReadFn fn) { readSi_ = std::move(fn); }

    // Power-on reset (the chips are held in reset by the board's latch; calling Reset() while the line is asserted keeps
    // the CPU stopped).
    void Reset();
    // The RESET pin (active low on the board; `asserted` true holds the CPU in reset and nothing executes).
    void SetResetLine(bool asserted);
    bool InReset() const { return inReset_; }

    // Runs at least `cycles` machine cycles (an instruction is never split); returns the cycles consumed.
    int Execute(int cycles);

    // Pins. The interrupt pin is edge-triggered on the logical rising edge (the board drives it from the 06XX chip
    // select); the TC pin counts falling edges when the external counter is enabled.
    void SetIrqLine(bool state);
    void SetTcLine(bool state);

    // Observation for tests and traces.
    struct Snapshot {
        std::uint16_t pc = 0;  // (PA << 6) + PC
        std::uint8_t a = 0, x = 0, y = 0, st = 0, zf = 0, cf = 0, vf = 0, sf = 0, pio = 0, th = 0, tl = 0, sb = 0;
        std::uint8_t si = 0;
    };
    Snapshot GetSnapshot() const;
    std::uint16_t Pc() const { return static_cast<std::uint16_t>((pa_ << 6) + pc_); }
    // Called before each instruction with its address and opcode (test and trace hook).
    using FetchObserver = std::function<void(std::uint16_t pc, std::uint8_t opcode)>;
    void SetFetchObserverForTest(FetchObserver fn) { fetchObserver_ = std::move(fn); }
    std::uint8_t DataRamForTest(std::uint8_t addr) const { return ram_[addr & dataMask_]; }

    // The complete execution state (not the program, the port callbacks or the pin levels the board holds).
    struct SavedState {
        std::array<std::uint8_t, 0x80> ram{};
        std::uint8_t pc = 0, pa = 0;
        std::array<std::uint16_t, 4> sp{};
        std::uint8_t si = 0, a = 0, x = 0, y = 0, st = 1, zf = 0, cf = 0, vf = 0, sf = 0, if_ = 0, pio = 0, th = 0, tl = 0, tp = 0, ctr = 0, sb = 0;
        std::uint16_t sbCount = 0;
        bool serialRunning = false;
        std::uint8_t oOutput = 0, pendingIrq = 0;
        bool inIrq = false, inReset = false;
        int icount = 0;
    };
    SavedState SaveState() const;
    void RestoreState(const SavedState& state);

private:
    std::uint8_t ReadOp(std::uint16_t addr) const { return program_[addr & programMask_]; }
    std::uint8_t RdMem(std::uint16_t addr) const { return ram_[addr & dataMask_] & 0x0f; }
    void WrMem(std::uint16_t addr, std::uint8_t v) { ram_[addr & dataMask_] = v & 0x0f; }
    std::uint16_t GetEa() const { return static_cast<std::uint16_t>((x_ << 4) + y_); }
    void IncPc() {
        pc_++;
        if (pc_ >= 0x40) {
            pc_ = 0;
            pa_++;
        }
    }

    void WritePla(std::uint8_t index);
    void PioEnable(std::uint8_t newPio);
    void IncrementTimer();
    void BurnCycles(int cycles);
    void SerialTick();

    std::array<std::uint8_t, 0x800> program_{};
    std::array<std::uint8_t, 0x80> ram_{};
    std::uint16_t programMask_;
    std::uint16_t dataMask_;

    std::uint8_t pc_ = 0, pa_ = 0;
    std::array<std::uint16_t, 4> sp_{};
    std::uint8_t si_ = 0;
    std::uint8_t a_ = 0, x_ = 0, y_ = 0;
    std::uint8_t st_ = 1, zf_ = 0, cf_ = 0, vf_ = 0, sf_ = 0, if_ = 0;
    std::uint8_t pio_ = 0;
    std::uint8_t th_ = 0, tl_ = 0, tp_ = 0, ctr_ = 0;
    std::uint8_t sb_ = 0;
    std::uint16_t sbCount_ = 0;
    bool serialRunning_ = false;
    std::uint8_t oOutput_ = 0;
    std::uint8_t pendingIrq_ = 0;
    bool inIrq_ = false;
    bool inReset_ = false;
    int icount_ = 0;

    ReadFn readK_;
    WriteOFn writeO_;
    WriteFn writeP_;
    std::array<ReadFn, 4> readR_;
    std::array<WriteFn, 4> writeR_;
    ReadFn readSi_;
    FetchObserver fetchObserver_;
};
