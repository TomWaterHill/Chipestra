// license:BSD-3-Clause
// copyright-holders:Steven Frew, Phil Stroffolino, Paul Leaman
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/bionicc.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/capcom/bionicc/bionic_commando_machine.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

BionicCommandoMachine::BionicCommandoMachine(std::vector<std::uint8_t> sound_rom)
    : sound_rom_(std::move(sound_rom)), clock_converter_(kNativeRuntimeTickRateHz, kZ80ClockRate) {
    sound_rom_.resize(kSoundRomSize, 0);
}

BionicCommandoMachine::~BionicCommandoMachine() = default;

std::uint64_t BionicCommandoMachine::CurrentCycle() const { return cpu_cycles_executed_ + cpu_->CyclesConsumedThisCall(); }

std::uint8_t BionicCommandoMachine::Read(std::uint16_t address) {
    if (address < 0x8000) return sound_rom_[address];
    if (address == 0x8000 || address == 0x8001) {
        SyncSound(CurrentCycle());
        return ym2151_->ReadStatus();
    }
    if (address == 0xA000) return latch_;
    if (address >= 0xC000 && address < 0xC800) return ram_[address - 0xC000];
    return 0x00;
}

void BionicCommandoMachine::Write(std::uint16_t address, std::uint8_t value) {
    if (address == 0x8000) {
        SyncSound(CurrentCycle());
        ym_address_ = value;
        ym2151_->WriteAddress(value);
    } else if (address == 0x8001) {
        SyncSound(CurrentCycle());
        if (write_observer_) write_observer_(CurrentCycle(), ym_address_, value);
        ym2151_->WriteData(value);
    } else if (address >= 0xC000 && address < 0xC800) {
        ram_[address - 0xC000] = value;
    }
}

void BionicCommandoMachine::Nmi() {
    cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Assert);
    cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Clear);
}

void BionicCommandoMachine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));

    // The YM2151's interrupt output is not connected on this board.
    auto ym2151 = std::make_unique<Ym2151DeviceAdapter>([](bool) {});
    ym2151_ = ym2151.get();
    device_manager_.Add(std::move(ym2151));

    cpu_->SetMemoryCallbacks([this](std::uint16_t address) { return Read(address); },
                             [this](std::uint16_t address, std::uint8_t value) { Write(address, value); });
    cpu_->SetIoCallbacks([](std::uint8_t) -> std::uint8_t { return 0x00; }, [](std::uint8_t, std::uint8_t) {});

    channels_.clear();
    for (std::uint32_t ch = 0; ch < kChannelCount; ++ch) {
        LogicalChannel channel;
        channel.Id = ch;
        channel.DeviceName = "YM2151";
        channel.ChannelName = "FM" + std::to_string(ch + 1);
        channel.NativeSampleRate =
            static_cast<std::uint32_t>(kZ80ClockRate.hz / Ym2151DeviceAdapter::kInputClocksPerSample);
        channel.RoutingGain = 4.0f * kYm2151RouteGain;
        channels_.push_back(std::move(channel));
    }
    ym2151_scratch_.assign(kChannelCount, {});

    ResetState();
    RunWarmup();
}

void BionicCommandoMachine::ResetState() {
    ram_.fill(0);
    cpu_->Reset();
    ym2151_->Reset();
    latch_ = kIdleLatchValue;
    ym_address_ = 0;
    pending_command_ = 0;
    pending_command_valid_ = false;
    command_sent_since_reset_ = false;
    driven_by_test_ = false;
    cumulative_ticks_processed_ = 0;
    cpu_cycles_executed_ = 0;
    sound_sync_cycle_ = 0;
    frames_delivered_ = 0;
    channels_registered_ = false;
}

void BionicCommandoMachine::RunWarmup() {
    static_assert(kBootWarmupTicks % kWarmupChunkTicks == 0, "warm-up must be a whole number of render chunks");
    for (std::uint64_t rendered = 0; rendered < kBootWarmupTicks; rendered += kWarmupChunkTicks) {
        Render(EmuDuration{kWarmupChunkTicks}, nullptr);
    }
}

void BionicCommandoMachine::Reset() {
    ResetState();
    RunWarmup();
}

void BionicCommandoMachine::Shutdown() {}

std::vector<LogicalChannel>& BionicCommandoMachine::LogicalChannels() { return channels_; }

void BionicCommandoMachine::SyncSound(std::uint64_t cpu_cycle_mark) {
    if (cpu_cycle_mark <= sound_sync_cycle_) return;
    const std::uint64_t delta = cpu_cycle_mark - sound_sync_cycle_;
    sound_sync_cycle_ = cpu_cycle_mark;
    ym2151_->Render(delta, ym2151_scratch_);
}

void BionicCommandoMachine::RunCpuUpToTicks(std::uint64_t absoluteTicks) {
    const std::uint64_t targetCycles = clock_converter_.TicksToCycles(EmuDuration(absoluteTicks));
    if (targetCycles > cpu_cycles_executed_) {
        cpu_->Execute(targetCycles - cpu_cycles_executed_);
        cpu_cycles_executed_ += cpu_->CyclesConsumedThisCall();
    }
}

void BionicCommandoMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : ym2151_scratch_) buffer.clear();

    const std::uint64_t end = cumulative_ticks_processed_ + duration.ticks;
    while (cumulative_ticks_processed_ < end) {
        const std::uint64_t nextFrame = (frames_delivered_ + 1) * kPixelsPerFrame * kNativeRuntimeTickRateHz / kPixelClockHz;
        const std::uint64_t stop = std::min(end, nextFrame);
        RunCpuUpToTicks(stop);
        cumulative_ticks_processed_ = stop;
        if (stop == nextFrame) {
            ++frames_delivered_;
            if (!driven_by_test_) {
                latch_ = pending_command_valid_ ? pending_command_ : kIdleLatchValue;
                pending_command_valid_ = false;
                Nmi();
            }
        }
    }
    SyncSound(clock_converter_.TicksToCycles(EmuDuration(end)));
    UpdateChannelRouting();

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < kChannelCount; ++ch) {
            sink->WriteSamples(channels_[ch].Id, ym2151_scratch_[ch].data(), ym2151_scratch_[ch].size());
        }
    }
}

void BionicCommandoMachine::UpdateChannelRouting() {
    // The board is mono: each enabled output of a YM2151 channel adds to both speakers at the route gain.
    for (std::uint32_t ch = 0; ch < kChannelCount; ++ch) {
        const int outputs = (ym2151_->ChannelOutputsLeft(ch) ? 1 : 0) + (ym2151_->ChannelOutputsRight(ch) ? 1 : 0);
        channels_[ch].RoutingGain = 2.0f * kYm2151RouteGain * static_cast<float>(outputs);
    }
}

void BionicCommandoMachine::SendCommand(const MusicCommand& command) {
    // A new song and the Music Stop track start from a Reset(), which silences the chip.
    if (command.Value == kIdleLatchValue) {
        Reset();
        return;
    }
    if (command_sent_since_reset_) Reset();
    pending_command_ = command.Value;
    pending_command_valid_ = true;
    command_sent_since_reset_ = true;
}

bool BionicCommandoMachine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
