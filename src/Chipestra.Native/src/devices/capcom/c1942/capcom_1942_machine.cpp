// license:BSD-3-Clause
// copyright-holders:Paul Leaman, Couriersud
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/1942.cpp, nl_1942.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/capcom/c1942/capcom_1942_machine.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

Capcom1942Machine::Capcom1942Machine(std::vector<std::uint8_t> sound_rom, std::vector<std::uint8_t> irq_prom)
    : irq_prom_(std::move(irq_prom)),
      sound_rom_(std::move(sound_rom)),
      clock_converter_(kNativeRuntimeTickRateHz, kZ80ClockRate) {
    sound_rom_.resize(kSoundRomSize, 0);
    irq_prom_.resize(kIrqPromSize, 0);
}

Capcom1942Machine::~Capcom1942Machine() = default;

std::uint64_t Capcom1942Machine::CurrentCycle() const { return cpu_cycles_executed_ + cpu_->CyclesConsumedThisCall(); }

std::uint8_t Capcom1942Machine::Read(std::uint16_t address) {
    if (address < 0x4000) return sound_rom_[address];
    if (address < 0x4800) return ram_[address - 0x4000];
    if (address == 0x6000) return latch_[0];
    if (address == 0x6001) return latch_[1];
    return 0x00;
}

void Capcom1942Machine::Write(std::uint16_t address, std::uint8_t value) {
    if (address >= 0x4000 && address < 0x4800) {
        ram_[address - 0x4000] = value;
    } else if (address == 0x8000 || address == 0x8001 || address == 0xC000 || address == 0xC001) {
        const int chip = address >= 0xC000 ? 1 : 0;
        SyncSound(CurrentCycle());
        if ((address & 1) == 0) {
            ay_address_[chip] = value;
            ay_[chip]->WriteAddress(value);
        } else {
            if (write_observer_) write_observer_(CurrentCycle(), chip, ay_address_[chip], value);
            ay_[chip]->WriteData(value);
        }
    }
}

std::uint64_t Capcom1942Machine::LineTicks(std::uint64_t line) const {
    return line * kPixelsPerLine * kNativeRuntimeTickRateHz / kPixelClockHz;
}

void Capcom1942Machine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
        auto ay = std::make_unique<Ay8910DeviceAdapter>(nullptr, nullptr, nullptr, nullptr, kAyLoadOhms);
        ay_[chip] = ay.get();
        device_manager_.Add(std::move(ay));
    }

    cpu_->SetMemoryCallbacks([this](std::uint16_t address) { return Read(address); },
                             [this](std::uint16_t address, std::uint8_t value) { Write(address, value); });
    cpu_->SetIoCallbacks([](std::uint8_t) -> std::uint8_t { return 0x00; }, [](std::uint8_t, std::uint8_t) {});

    channels_.clear();
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
        for (std::uint32_t ch = 0; ch < Ay8910DeviceAdapter::kChannelCount; ++ch) {
            LogicalChannel channel;
            channel.Id = chip * Ay8910DeviceAdapter::kChannelCount + ch;
            channel.DeviceName = "AY8910";
            channel.ChannelName = "AY" + std::to_string(chip + 1) + " " + std::to_string(ch + 1);
            channel.NativeSampleRate =
                static_cast<std::uint32_t>(kAyClockRate.hz / Ay8910DeviceAdapter::kInputClocksPerSample);
            channel.RoutingGain = 2.0f * kAyRouteGain;
            channels_.push_back(std::move(channel));
        }
        ay_scratch_[chip].assign(Ay8910DeviceAdapter::kChannelCount, {});
    }

    ResetState();
    RunWarmup();
}

void Capcom1942Machine::ResetState() {
    ram_.fill(0);
    cpu_->Reset();
    for (Ay8910DeviceAdapter* ay : ay_) ay->Reset();
    latch_ = {kIdleLatchValue, 0};
    command_ends_ = 0;
    line_ = 0;
    ay_address_.fill(0);
    command_sent_since_reset_ = false;
    cumulative_ticks_processed_ = 0;
    cpu_cycles_executed_ = 0;
    sound_sync_cycle_ = 0;
    channels_registered_ = false;
}

void Capcom1942Machine::RunWarmup() {
    static_assert(kBootWarmupTicks % kWarmupChunkTicks == 0, "warm-up must be a whole number of render chunks");
    for (std::uint64_t rendered = 0; rendered < kBootWarmupTicks; rendered += kWarmupChunkTicks) {
        Render(EmuDuration{kWarmupChunkTicks}, nullptr);
    }
}

void Capcom1942Machine::Reset() {
    ResetState();
    RunWarmup();
}

void Capcom1942Machine::Shutdown() {}

std::vector<LogicalChannel>& Capcom1942Machine::LogicalChannels() { return channels_; }

void Capcom1942Machine::SyncSound(std::uint64_t cpu_cycle_mark) {
    // The AY chips run at half the Z80's clock.
    const std::uint64_t target = cpu_cycle_mark / 2;
    if (target <= sound_sync_cycle_) return;
    const std::uint64_t delta = target - sound_sync_cycle_;
    sound_sync_cycle_ = target;
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) ay_[chip]->Render(delta, ay_scratch_[chip]);
}

void Capcom1942Machine::RunCpuUpToTicks(std::uint64_t absoluteTicks) {
    const std::uint64_t targetCycles = clock_converter_.TicksToCycles(EmuDuration(absoluteTicks));
    if (targetCycles > cpu_cycles_executed_) {
        cpu_->Execute(targetCycles - cpu_cycles_executed_);
        cpu_cycles_executed_ += cpu_->CyclesConsumedThisCall();
    }
}

void Capcom1942Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (auto& chip : ay_scratch_) {
        for (std::vector<float>& buffer : chip) buffer.clear();
    }

    const std::uint64_t end = cumulative_ticks_processed_ + duration.ticks;
    while (cumulative_ticks_processed_ < end) {
        const std::uint64_t nextLine = LineTicks(line_);
        std::uint64_t stop = std::min(end, nextLine);
        if (command_ends_ != 0) stop = std::min(stop, command_ends_);
        RunCpuUpToTicks(stop);
        cumulative_ticks_processed_ = stop;
        if (stop == nextLine) {
            if ((irq_prom_[(line_ % kLinesPerFrame) & 0xFF] & 0x04) != 0) cpu_->AssertIrqHoldLine();
            ++line_;
        }
        if (stop == command_ends_) {
            latch_[0] = kIdleLatchValue;
            command_ends_ = 0;
        }
    }
    SyncSound(clock_converter_.TicksToCycles(EmuDuration(end)));

    if (sink != nullptr) {
        for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
            for (std::uint32_t ch = 0; ch < Ay8910DeviceAdapter::kChannelCount; ++ch) {
                sink->WriteSamples(channels_[chip * Ay8910DeviceAdapter::kChannelCount + ch].Id,
                                   ay_scratch_[chip][ch].data(), ay_scratch_[chip][ch].size());
            }
        }
    }
}

void Capcom1942Machine::SendCommand(const MusicCommand& command) {
    // A new song and the Music Stop track start from a Reset(), which silences both chips.
    if (command.Value == kStopCommand) {
        Reset();
        return;
    }
    if (command_sent_since_reset_) Reset();
    command_sent_since_reset_ = true;
    latch_[0] = command.Value;
    command_ends_ = cumulative_ticks_processed_ + kCommandHoldTicks;
}

bool Capcom1942Machine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
