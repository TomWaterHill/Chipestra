// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/shared/timeplt_a.cpp, src/mame/konami/timeplt.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/konami/timeplt/timeplt_machine.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

TimePilotMachine::TimePilotMachine(std::vector<std::uint8_t> sound_rom)
    : sound_rom_(std::move(sound_rom)), clock_converter_(kNativeRuntimeTickRateHz, kZ80ClockRate) {
    sound_rom_.resize(kSoundRomSize, 0);
}

TimePilotMachine::~TimePilotMachine() = default;

std::uint64_t TimePilotMachine::CurrentCycle() const { return cpu_cycles_executed_ + cpu_->CyclesConsumedThisCall(); }

std::uint8_t TimePilotMachine::Read(std::uint16_t address) {
    if (address < 0x3000) return sound_rom_[address];
    if (address < 0x4000) return ram_[address & 0x3FF];
    if (address < 0x8000 && (address & 0x1000) == 0) {
        const int chip = (address >> 13) & 1;  // 0x4000 is AY #1, 0x6000 AY #2
        SyncSound(CurrentCycle());
        return ay_[chip]->ReadData();
    }
    return 0x00;
}

void TimePilotMachine::Write(std::uint16_t address, std::uint8_t value) {
    if (address >= 0x8000) {
        SyncSound(CurrentCycle());
        SetFilters(static_cast<std::uint16_t>(address - 0x8000));
    } else if (address >= 0x4000) {
        const int chip = (address >> 13) & 1;
        SyncSound(CurrentCycle());
        if ((address & 0x1000) != 0) {
            ay_address_[chip] = value;
            ay_[chip]->WriteAddress(value);
        } else {
            if (write_observer_) write_observer_(CurrentCycle(), chip, ay_address_[chip], value);
            ay_[chip]->WriteData(value);
        }
    } else if (address >= 0x3000) {
        ram_[address & 0x3FF] = value;
    }
}

// Two address bits per channel add 0.22uF (the lower one) and 0.047uF to the channel's low-pass; the resistance is the
// board's 1k in parallel with 5.1k. Address bits 0-5 are AY #2's channels, 6-11 AY #1's.
void TimePilotMachine::SetFilters(std::uint16_t offset) {
    constexpr double kOhms = 1000.0 * 5100.0 / 6100.0;
    constexpr double kSampleRate = static_cast<double>(kAyClockRate.hz) / Ay8910DeviceAdapter::kInputClocksPerSample;
    for (std::uint32_t i = 0; i < kChannelCount; ++i) {
        const int chip = i < 3 ? 1 : 0;
        const std::uint32_t channel = i % 3;
        const int bits = (offset >> (2 * i)) & 3;
        const double farads = ((bits & 1) != 0 ? 0.22e-6 : 0.0) + ((bits & 2) != 0 ? 0.047e-6 : 0.0);
        if (farads == 0.0) {
            filter_k_[chip][channel] = 1.0f;
            filter_memory_[chip][channel] = 0.0f;
        } else {
            filter_k_[chip][channel] = static_cast<float>(1.0 - std::exp(-1.0 / (kOhms * farads * kSampleRate)));
        }
    }
}

void TimePilotMachine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
        std::unique_ptr<Ay8910DeviceAdapter> ay;
        if (chip == 0) {
            ay = std::make_unique<Ay8910DeviceAdapter>(
                nullptr, nullptr, [this] { return latch_; },
                [this] {
                    // A divide-by-512 and a divide-by-10 counter on the Z80's clock drive the upper bits.
                    static constexpr std::array<std::uint8_t, 10> kTimer = {0x00, 0x10, 0x20, 0x30, 0x40,
                                                                            0x90, 0xA0, 0xB0, 0xA0, 0xD0};
                    return kTimer[(CurrentCycle() / 512) % 10];
                });
        } else {
            ay = std::make_unique<Ay8910DeviceAdapter>();
        }
        ay->SetLegacyNormalizedSeparateOutput(true);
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

void TimePilotMachine::ResetState() {
    ram_.fill(0);
    cpu_->Reset();
    for (Ay8910DeviceAdapter* ay : ay_) ay->Reset();
    latch_ = 0;
    for (auto& chip : filter_k_) chip.fill(1.0f);
    for (auto& chip : filter_memory_) chip.fill(0.0f);
    ay_address_.fill(0);
    command_sent_since_reset_ = false;
    cumulative_ticks_processed_ = 0;
    cpu_cycles_executed_ = 0;
    sound_sync_cycle_ = 0;
    channels_registered_ = false;
}

void TimePilotMachine::RunWarmup() {
    static_assert(kBootWarmupTicks % kWarmupChunkTicks == 0, "warm-up must be a whole number of render chunks");
    for (std::uint64_t rendered = 0; rendered < kBootWarmupTicks; rendered += kWarmupChunkTicks) {
        Render(EmuDuration{kWarmupChunkTicks}, nullptr);
    }
}

void TimePilotMachine::Reset() {
    ResetState();
    RunWarmup();
}

void TimePilotMachine::Shutdown() {}

std::vector<LogicalChannel>& TimePilotMachine::LogicalChannels() { return channels_; }

void TimePilotMachine::SyncSound(std::uint64_t cpu_cycle_mark) {
    // The AY chips run at the Z80's clock.
    if (cpu_cycle_mark <= sound_sync_cycle_) return;
    const std::uint64_t delta = cpu_cycle_mark - sound_sync_cycle_;
    sound_sync_cycle_ = cpu_cycle_mark;
    for (std::uint32_t chip = 0; chip < kChipCount; ++chip) {
        const std::size_t before = ay_scratch_[chip][0].size();
        ay_[chip]->Render(delta, ay_scratch_[chip]);
        for (std::uint32_t ch = 0; ch < Ay8910DeviceAdapter::kChannelCount; ++ch) {
            const float k = filter_k_[chip][ch];
            float& memory = filter_memory_[chip][ch];
            std::vector<float>& samples = ay_scratch_[chip][ch];
            if (k == 1.0f) continue;
            for (std::size_t i = before; i < samples.size(); ++i) {
                memory += (samples[i] - memory) * k;
                samples[i] = memory;
            }
        }
    }
}

void TimePilotMachine::RunCpuUpToTicks(std::uint64_t absoluteTicks) {
    const std::uint64_t targetCycles = clock_converter_.TicksToCycles(EmuDuration(absoluteTicks));
    if (targetCycles > cpu_cycles_executed_) {
        cpu_->Execute(targetCycles - cpu_cycles_executed_);
        cpu_cycles_executed_ += cpu_->CyclesConsumedThisCall();
    }
}

void TimePilotMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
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
    RunCpuUpToTicks(end);
    cumulative_ticks_processed_ = end;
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

void TimePilotMachine::SendCommand(const MusicCommand& command) {
    // A new song and the Music Stop track start from a Reset(), which silences both chips.
    if (command.Value == kStopCommand) {
        Reset();
        return;
    }
    if (command_sent_since_reset_) Reset();
    command_sent_since_reset_ = true;
    latch_ = command.Value;
    cpu_->AssertIrqHoldLine();
}

bool TimePilotMachine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
