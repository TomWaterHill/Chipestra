// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_custom_mcus.h"

#include <utility>

// The wiring of the four chips is adapted from MAME (tag mame0289): src/mame/namco/namco51.cpp, namco52.cpp, namco53.cpp
// and namco54.cpp (license:BSD-3-Clause, copyright-holders:Mike Harris, Aaron Giles). See THIRD-PARTY-NOTICES.md.

NamcoCustomMcu::NamcoCustomMcu(std::vector<std::uint8_t> rom) : cpu_(MameDerivedMb88xxAdapter::Config{10, 6}) {
    cpu_.SetProgram(std::move(rom));
}

void NamcoCustomMcu::PowerOn() {
    running_ = false;
    mcuCyclesDone_ = 0;
    cpu_.Reset();
    cpu_.SetResetLine(true);
}

NamcoCustomMcu::SavedState NamcoCustomMcu::Save() const {
    SavedState s;
    s.cpu = cpu_.SaveState();
    s.mcuCyclesDone = mcuCyclesDone_;
    s.running = running_;
    SaveExtra(s.extra);
    return s;
}

void NamcoCustomMcu::Restore(const SavedState& s) {
    cpu_.RestoreState(s.cpu);
    mcuCyclesDone_ = s.mcuCyclesDone;
    running_ = s.running;
    RestoreExtra(s.extra);
}

void NamcoCustomMcu::SetRun(bool run) {
    running_ = run;
    cpu_.SetResetLine(!run);
}

void NamcoCustomMcu::ChipSelect(bool asserted) { cpu_.SetIrqLine(asserted); }

void NamcoCustomMcu::RunTo(std::uint64_t cpuCycles) {
    const std::uint64_t target = cpuCycles / kCpuCyclesPerMcuCycle;
    if (!running_) {
        if (mcuCyclesDone_ < target) mcuCyclesDone_ = target;
        return;
    }
    while (mcuCyclesDone_ < target) {
        // One instruction at a time, so that the output writes can be timed to the machine cycle.
        const int used = cpu_.Execute(1);
        if (used <= 0) {
            mcuCyclesDone_ = target;
            break;
        }
        mcuCyclesDone_ += static_cast<std::uint64_t>(used);
    }
}

// ---- 54XX ----

Namco54xx::Namco54xx(std::vector<std::uint8_t> rom, OutputFn out) : NamcoCustomMcu(std::move(rom)), out_(std::move(out)) {
    cpu_.SetReadK([this]() -> std::uint8_t { return latchedCommand_ >> 4; });
    cpu_.SetReadR(0, [this]() -> std::uint8_t { return latchedCommand_ & 0x0f; });
    cpu_.SetWriteO([this](std::uint8_t value, std::uint8_t mask) {
        if (out_) out_(mask == 0x0f ? 0 : 1, mask == 0x0f ? (value & 0x0f) : (value >> 4));
    });
    cpu_.SetWriteR(1, [this](std::uint8_t value) {
        if (out_) out_(2, value & 0x0f);
    });
}

void Namco54xx::PowerOn() {
    latchedCommand_ = 0;
    NamcoCustomMcu::PowerOn();
}

// ---- 52XX ----

Namco52xx::Namco52xx(std::vector<std::uint8_t> rom, RomReadFn romRead, OutputFn out)
    : NamcoCustomMcu(std::move(rom)), romRead_(std::move(romRead)), out_(std::move(out)) {
    cpu_.SetReadK([this]() -> std::uint8_t { return latchedCommand_ & 0x0f; });
    cpu_.SetReadSi([this]() -> std::uint8_t { return siLevel_; });
    cpu_.SetReadR(0, [this]() -> std::uint8_t { return (romRead_ ? romRead_(address_) : 0xff) & 0x0f; });
    cpu_.SetReadR(1, [this]() -> std::uint8_t { return (romRead_ ? romRead_(address_) : 0xff) >> 4; });
    cpu_.SetWriteR(2, [this](std::uint8_t value) { address_ = static_cast<std::uint16_t>((address_ & 0xfff0) | (value & 0x0f)); });
    cpu_.SetWriteR(3, [this](std::uint8_t value) { address_ = static_cast<std::uint16_t>((address_ & 0xff0f) | ((value & 0x0f) << 4)); });
    cpu_.SetWriteO([this](std::uint8_t value, std::uint8_t) { address_ = static_cast<std::uint16_t>((address_ & 0x00ff) | (value << 8)); });
    cpu_.SetWriteP([this](std::uint8_t value) {
        if (out_) out_(value & 0x0f);
    });
}

void Namco52xx::PowerOn() {
    latchedCommand_ = 0;
    address_ = 0;
    NamcoCustomMcu::PowerOn();
}

// ---- 51XX ----

Namco51xx::Namco51xx(std::vector<std::uint8_t> rom, std::array<InputFn, 4> inputs, OutputFn out)
    : NamcoCustomMcu(std::move(rom)), inputs_(std::move(inputs)), out_(std::move(out)) {
    cpu_.SetReadK([this]() -> std::uint8_t { return static_cast<std::uint8_t>((rw_ << 3) | (portO_ & 0x07)); });
    for (int n = 0; n < 4; ++n) {
        cpu_.SetReadR(n, [this, n]() -> std::uint8_t { return inputs_[n] ? (inputs_[n]() & 0x0f) : 0; });
    }
    cpu_.SetWriteO([this](std::uint8_t value, std::uint8_t) { portO_ = value; });
    cpu_.SetWriteP([this](std::uint8_t value) {
        if (out_) out_(value);
    });
}

void Namco51xx::VBlank(bool blanking) { cpu_.SetTcLine(!blanking); }

void Namco51xx::PowerOn() {
    portO_ = 0;
    rw_ = 0;
    NamcoCustomMcu::PowerOn();
}

// ---- 53XX ----

Namco53xx::Namco53xx(std::vector<std::uint8_t> rom, std::array<InputFn, 4> inputs) : NamcoCustomMcu(std::move(rom)), inputs_(std::move(inputs)) {
    cpu_.SetReadK([]() -> std::uint8_t { return 0; });
    for (int n = 0; n < 4; ++n) {
        cpu_.SetReadR(n, [this, n]() -> std::uint8_t { return inputs_[n] ? (inputs_[n]() & 0x0f) : 0; });
    }
    cpu_.SetWriteO([this](std::uint8_t value, std::uint8_t) { portO_ = value; });
}

void Namco53xx::PowerOn() {
    portO_ = 0;
    NamcoCustomMcu::PowerOn();
}
