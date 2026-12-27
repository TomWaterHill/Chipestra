// license:BSD-3-Clause
// copyright-holders:Paul Leaman, Pierpaolo Prazzoli
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/1943.cpp, gng.cpp, lwings.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/capcom/ym2203x2/capcom_2203_machine.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

const Capcom2203Machine::Board Capcom2203Machine::kBoard1943{
    6'000'000, 384 * 262, {32 * 384, 96 * 384, 160 * 384, 224 * 384}, 4, 0.15f, 0.10f};
const Capcom2203Machine::Board Capcom2203Machine::kBoardGng{240, 1, {1}, 1, 0.40f, 0.20f};
const Capcom2203Machine::Board Capcom2203Machine::kBoardLwings{
    6'000'000, 384 * 282, {32 * 384, 96 * 384, 160 * 384, 224 * 384}, 4, 0.20f, 0.10f};

Capcom2203Machine::Capcom2203Machine(const Board& board, std::vector<std::uint8_t> sound_rom)
    : board_(board), sound_rom_(std::move(sound_rom)), clock_converter_(kNativeRuntimeTickRateHz, kZ80ClockRate) {
    sound_rom_.resize(kSoundRomSize, 0);
}

Capcom2203Machine::~Capcom2203Machine() = default;

std::uint8_t Capcom2203Machine::Read(std::uint16_t address) {
    if (address < 0x8000) return sound_rom_[address];
    if (address >= 0xC000 && address < 0xC800) return ram_[address - 0xC000];
    if (address == 0xC800) return latch_;
    return 0x00;
}

void Capcom2203Machine::Write(std::uint16_t address, std::uint8_t value) {
    if (address >= 0xC000 && address < 0xC800) {
        ram_[address - 0xC000] = value;
    } else if (address >= 0xE000 && address < 0xE004) {
        const std::uint32_t chip = (address >> 1) & 1;
        const std::uint64_t cycle = cpu_cycles_executed_ + cpu_->CyclesConsumedThisCall();
        SyncSound(cycle);
        if ((address & 1) == 0) {
            ym_address_[chip] = value;
            ym_[chip]->WriteAddress(value);
        } else {
            if (write_observer_) write_observer_(cycle, static_cast<int>(chip), ym_address_[chip], value);
            ym_[chip]->WriteData(value);
        }
    }
}

void Capcom2203Machine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
        auto ym = std::make_unique<Ym2203DeviceAdapter>();
        ym_[chip] = ym.get();
        device_manager_.Add(std::move(ym));
    }

    cpu_->SetMemoryCallbacks([this](std::uint16_t address) { return Read(address); },
                             [this](std::uint16_t address, std::uint8_t value) { Write(address, value); });
    cpu_->SetIoCallbacks([](std::uint8_t) -> std::uint8_t { return 0x00; }, [](std::uint8_t, std::uint8_t) {});

    constexpr auto kSampleRate =
        static_cast<std::uint32_t>(kYmClockRate.hz / Ym2203DeviceAdapter::kInputClocksPerSample);
    channels_.clear();
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
        for (std::uint32_t ch = 0; ch < Ym2203DeviceAdapter::kChannelCount; ++ch) {
            const bool fm = ch < Ym2203DeviceAdapter::kFmChannelCount;
            LogicalChannel channel;
            channel.Id = chip * Ym2203DeviceAdapter::kChannelCount + ch;
            channel.DeviceName = "YM2203";
            // "YM<chip> FM<n>" / "YM<chip> PSG<n>", the form the channel strip reads the chip number from.
            channel.ChannelName = "YM" + std::to_string(chip + 1) +
                                  (fm ? " FM" + std::to_string(ch + 1)
                                      : " PSG" + std::to_string(ch - Ym2203DeviceAdapter::kFmChannelCount + 1));
            channel.NativeSampleRate = kSampleRate;
            channel.RoutingGain = 2.0f * (fm ? board_.fmRouteGain : board_.ssgRouteGain);
            channels_.push_back(std::move(channel));
        }
        ym_scratch_[chip].assign(Ym2203DeviceAdapter::kChannelCount, {});
    }

    ResetState();
    RunWarmup();
}

void Capcom2203Machine::ResetState() {
    ram_.fill(0);
    cpu_->Reset();
    for (Ym2203DeviceAdapter* ym : ym_) ym->Reset();
    latch_ = kIdleLatchValue;
    command_ends_ = 0;
    ym_address_.fill(0);
    command_sent_since_reset_ = false;
    cumulative_ticks_processed_ = 0;
    cpu_cycles_executed_ = 0;
    interrupts_delivered_ = 0;
    sound_sync_cycle_ = 0;
    channels_registered_ = false;
}

void Capcom2203Machine::RunWarmup() {
    static_assert(kBootWarmupTicks % kWarmupChunkTicks == 0, "warm-up must be a whole number of render chunks");
    for (std::uint64_t rendered = 0; rendered < kBootWarmupTicks; rendered += kWarmupChunkTicks) {
        Render(EmuDuration{kWarmupChunkTicks}, nullptr);
    }
}

void Capcom2203Machine::Reset() {
    ResetState();
    RunWarmup();
}

void Capcom2203Machine::Shutdown() {}

std::vector<LogicalChannel>& Capcom2203Machine::LogicalChannels() { return channels_; }

std::uint64_t Capcom2203Machine::InterruptTicks(std::uint64_t number) const {
    const std::uint64_t time = number / board_.interruptCount * board_.period +
                               board_.interrupts[number % board_.interruptCount];
    return time * kNativeRuntimeTickRateHz / board_.timeBaseHz;
}

void Capcom2203Machine::SyncSound(std::uint64_t cpu_cycle_mark) {
    // The YM2203s run at half the Z80's clock.
    const std::uint64_t target = cpu_cycle_mark / 2;
    if (target <= sound_sync_cycle_) return;
    const std::uint64_t delta = target - sound_sync_cycle_;
    sound_sync_cycle_ = target;
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) ym_[chip]->Render(delta, ym_scratch_[chip]);
}

void Capcom2203Machine::RunCpuUpToTicks(std::uint64_t absoluteTicks) {
    const std::uint64_t targetCycles = clock_converter_.TicksToCycles(EmuDuration(absoluteTicks));
    if (targetCycles > cpu_cycles_executed_) {
        cpu_->Execute(targetCycles - cpu_cycles_executed_);
        cpu_cycles_executed_ += cpu_->CyclesConsumedThisCall();
    }
}

void Capcom2203Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (auto& chip : ym_scratch_) {
        for (std::vector<float>& buffer : chip) buffer.clear();
    }

    const std::uint64_t end = cumulative_ticks_processed_ + duration.ticks;
    while (cumulative_ticks_processed_ < end) {
        const std::uint64_t nextInterrupt = InterruptTicks(interrupts_delivered_);
        std::uint64_t stop = std::min(end, nextInterrupt);
        if (command_ends_ != 0) stop = std::min(stop, command_ends_);
        RunCpuUpToTicks(stop);
        cumulative_ticks_processed_ = stop;
        if (stop == nextInterrupt) {
            cpu_->AssertIrqHoldLine();
            ++interrupts_delivered_;
        }
        if (stop == command_ends_) {
            latch_ = kIdleLatchValue;
            command_ends_ = 0;
        }
    }
    SyncSound(clock_converter_.TicksToCycles(EmuDuration(end)));

    if (sink != nullptr) {
        for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
            for (std::uint32_t ch = 0; ch < Ym2203DeviceAdapter::kChannelCount; ++ch) {
                sink->WriteSamples(channels_[chip * Ym2203DeviceAdapter::kChannelCount + ch].Id,
                                   ym_scratch_[chip][ch].data(), ym_scratch_[chip][ch].size());
            }
        }
    }
}

void Capcom2203Machine::SendCommand(const MusicCommand& command) {
    // A new song and the Music Stop track start from a Reset(), which silences both chips.
    if (command.Value == kIdleLatchValue) {
        Reset();
        return;
    }
    if (command_sent_since_reset_) Reset();
    latch_ = command.Value;
    command_ends_ = cumulative_ticks_processed_ + kCommandHoldTicks;
    command_sent_since_reset_ = true;
}

bool Capcom2203Machine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
