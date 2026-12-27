// license:BSD-3-Clause
// copyright-holders:Luca Elia, David Haywood
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/jaleco/megasys1.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/jaleco/megasys1/megasys1_machine.h"

#include <algorithm>
#include <string>
#include <utility>

Megasys1Machine::Megasys1Machine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> oki1_rom,
                                 std::vector<std::uint8_t> oki2_rom)
    : program_(std::move(program)),
      oki1_rom_(std::move(oki1_rom)),
      oki2_rom_(std::move(oki2_rom)),
      ram_(0x10000, 0),
      clock_converter_(kNativeRuntimeTickRateHz, kCpuClockRate) {
    program_.resize(kProgramSize, 0);
    oki1_rom_.resize(kOkiRomSize, 0xFF);
    oki2_rom_.resize(kOkiRomSize, 0xFF);
}

Megasys1Machine::~Megasys1Machine() = default;

std::uint64_t Megasys1Machine::AccessCycle() const { return cycles_ + cpu_->CyclesConsumedThisCall(); }

void Megasys1Machine::SyncYm(std::uint64_t cpuCycle) {
    const std::uint64_t target = cpuCycle * kYmClockRate.hz / kCpuClockRate.hz;
    if (target <= ym_clocks_rendered_) return;
    const std::uint64_t delta = target - ym_clocks_rendered_;
    ym_clocks_rendered_ = target;
    ym2151_->Render(delta, ym2151_scratch_);
}

void Megasys1Machine::SyncOki(std::uint64_t cpuCycle) {
    const std::uint64_t target = cpuCycle * kOkiClockRate.hz / kCpuClockRate.hz;
    if (target <= oki_clocks_rendered_) return;
    const std::uint64_t delta = target - oki_clocks_rendered_;
    oki_clocks_rendered_ = target;
    oki1_->Render(delta, oki1_scratch_);
    oki2_->Render(delta, oki2_scratch_);
}

void Megasys1Machine::UpdateInterruptLevel() { cpu_->SetInterruptLevel(irq_pending_ ? 4 : 0); }

std::uint8_t Megasys1Machine::Read(std::uint32_t address) {
    address &= 0xFFFFFF;
    if (address < kProgramSize) return program_[address];
    if (address >= 0x0E0000 && address < 0x100000) return ram_[address & 0xFFFF];
    if (address == 0x040000) return static_cast<std::uint8_t>(latch_ >> 8);
    if (address == 0x040001) return static_cast<std::uint8_t>(latch_);
    if (address == 0x080001 || address == 0x080003) {
        SyncYm(AccessCycle());
        return ym2151_->ReadStatus();
    }
    return 0x00;  // includes the M6295 status, which reads as 0 on this board
}

void Megasys1Machine::Write(std::uint32_t address, std::uint8_t value) {
    address &= 0xFFFFFF;
    if (address >= 0x0E0000 && address < 0x100000) {
        ram_[address & 0xFFFF] = value;
        return;
    }
    if ((address & 1) == 0) return;  // the chips are on the low byte of the data bus
    if (address == 0x080001) {
        SyncYm(AccessCycle());
        ym_address_ = value;
        ym2151_->WriteAddress(value);
    } else if (address == 0x080003) {
        SyncYm(AccessCycle());
        if (write_observer_) write_observer_(AccessCycle(), ym_address_, value);
        ym2151_->WriteData(value);
    } else if (address == 0x0A0001 || address == 0x0A0003) {
        SyncOki(AccessCycle());
        if (write_observer_) write_observer_(AccessCycle(), 0x100, value);
        oki1_->Write(value);
    } else if (address == 0x0C0001 || address == 0x0C0003) {
        SyncOki(AccessCycle());
        if (write_observer_) write_observer_(AccessCycle(), 0x200, value);
        oki2_->Write(value);
    }
}

void Megasys1Machine::Initialize() {
    auto cpu = std::make_unique<MameDerivedM68000Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    cpu_->SetStandardTimings(true);
    cpu_->SetExactJumpTimings(true);

    auto ym2151 = std::make_unique<Ym2151DeviceAdapter>([this](bool asserted) {
        if (!asserted) return;
        irq_pending_ = true;
        UpdateInterruptLevel();
    });
    ym2151_ = ym2151.get();
    device_manager_.Add(std::move(ym2151));

    auto oki1 = std::make_unique<Okim6295DeviceAdapter>(oki1_rom_, Okim6295DeviceAdapter::Pin7::High);
    oki1_ = oki1.get();
    device_manager_.Add(std::move(oki1));
    auto oki2 = std::make_unique<Okim6295DeviceAdapter>(oki2_rom_, Okim6295DeviceAdapter::Pin7::High);
    oki2_ = oki2.get();
    device_manager_.Add(std::move(oki2));

    cpu_->SetMemoryCallbacks([this](std::uint32_t address) { return Read(address); },
                             [this](std::uint32_t address, std::uint8_t value) { Write(address, value); });
    // Both sources hold interrupt 4 until the CPU takes it.
    cpu_->SetAutovectorAcknowledgeCallback([this](std::uint8_t) {
        irq_pending_ = false;
        UpdateInterruptLevel();
    });

    channels_.clear();
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        LogicalChannel channel;
        channel.Id = kYm2151Base + ch;
        channel.DeviceName = "YM2151";
        channel.ChannelName = "FM" + std::to_string(ch + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kYmClockRate.hz / Ym2151DeviceAdapter::kInputClocksPerSample);
        channel.RoutingGain = 2.0f * kYm2151RouteGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t chip = 0; chip < 2; ++chip) {
        for (std::uint32_t v = 0; v < Okim6295DeviceAdapter::kVoiceCount; ++v) {
            LogicalChannel channel;
            channel.Id = (chip == 0 ? kOki1Base : kOki2Base) + v;
            channel.DeviceName = chip == 0 ? "OKIM6295 #1" : "OKIM6295 #2";
            channel.ChannelName = "Voice" + std::to_string(v + 1);
            channel.NativeSampleRate = static_cast<std::uint32_t>(kOkiClockRate.hz / oki1_->Divisor());
            channel.RoutingGain = 2.0f * kOkiRouteGain;
            channels_.push_back(std::move(channel));
        }
    }
    ym2151_scratch_.assign(Ym2151DeviceAdapter::kChannelCount, {});
    oki1_scratch_.assign(Okim6295DeviceAdapter::kVoiceCount, {});
    oki2_scratch_.assign(Okim6295DeviceAdapter::kVoiceCount, {});

    ResetState();
    RunWarmup();
}

void Megasys1Machine::ResetState() {
    std::fill(ram_.begin(), ram_.end(), std::uint8_t{0});
    latch_ = 0;
    latch_driven_by_test_ = false;
    frames_delivered_ = 0;
    ym_address_ = 0;
    irq_pending_ = false;
    command_sent_since_reset_ = false;
    cumulative_ticks_processed_ = 0;
    cycles_ = 0;
    ym_clocks_rendered_ = 0;
    oki_clocks_rendered_ = 0;
    channels_registered_ = false;
    ym2151_->Reset();
    oki1_->Reset();
    oki2_->Reset();
    cpu_->SetInterruptLevel(0);
    cpu_->Reset();
}

void Megasys1Machine::RunWarmup() {
    static_assert(kBootWarmupTicks % kWarmupChunkTicks == 0, "warm-up must be a whole number of render chunks");
    for (std::uint64_t rendered = 0; rendered < kBootWarmupTicks; rendered += kWarmupChunkTicks) {
        Render(EmuDuration{kWarmupChunkTicks}, nullptr);
    }
}

void Megasys1Machine::Reset() {
    ResetState();
    RunWarmup();
}

void Megasys1Machine::Shutdown() {}

std::vector<LogicalChannel>& Megasys1Machine::LogicalChannels() { return channels_; }

void Megasys1Machine::RunCpuUpTo(std::uint64_t targetCycles) {
    while (cycles_ < targetCycles) {
        // Short steps, so that the YM2151's timer interrupt reaches the CPU without delay.
        const std::uint64_t stop = std::min<std::uint64_t>(targetCycles, cycles_ + 64);
        cpu_->Execute(stop - cycles_);
        // A stopped CPU consumes no cycles: the time passes all the same.
        const std::uint64_t consumed = cpu_->CyclesConsumedThisCall();
        cycles_ += consumed != 0 ? consumed : stop - cycles_;
        SyncYm(cycles_);
        SyncOki(cycles_);
    }
}

void Megasys1Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (auto* scratch : {&ym2151_scratch_, &oki1_scratch_, &oki2_scratch_}) {
        for (std::vector<float>& buffer : *scratch) buffer.clear();
    }
    const std::uint64_t end = cumulative_ticks_processed_ + duration.ticks;
    while (cumulative_ticks_processed_ < end) {
        const std::uint64_t nextFrame = FrameEndTicks(frames_delivered_ + 1);
        const std::uint64_t stop = std::min(end, nextFrame);
        RunCpuUpTo(clock_converter_.TicksToCycles(EmuDuration(stop)));
        cumulative_ticks_processed_ = stop;
        if (stop == nextFrame) {
            ++frames_delivered_;
            if (!latch_driven_by_test_) WriteLatch(latch_);
        }
    }
    UpdateChannelRouting();

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
            sink->WriteSamples(channels_[kYm2151Base + ch].Id, ym2151_scratch_[ch].data(), ym2151_scratch_[ch].size());
        }
        for (std::uint32_t v = 0; v < Okim6295DeviceAdapter::kVoiceCount; ++v) {
            sink->WriteSamples(channels_[kOki1Base + v].Id, oki1_scratch_[v].data(), oki1_scratch_[v].size());
            sink->WriteSamples(channels_[kOki2Base + v].Id, oki2_scratch_[v].data(), oki2_scratch_[v].size());
        }
    }
}

void Megasys1Machine::UpdateChannelRouting() {
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        const bool left = ym2151_->ChannelOutputsLeft(ch);
        const bool right = ym2151_->ChannelOutputsRight(ch);
        LogicalChannel& channel = channels_[kYm2151Base + ch];
        channel.RoutingGain = kYm2151RouteGain * static_cast<float>((left ? 1 : 0) + (right ? 1 : 0));
        if (!channel.PanOverridden) channel.Pan = (left == right) ? 0.0f : (left ? -1.0f : 1.0f);
    }
}

std::uint64_t Megasys1Machine::FrameEndTicks(std::uint64_t frame) const {
    return frame * kPixelsPerFrame * kNativeRuntimeTickRateHz / kPixelClockHz;
}

void Megasys1Machine::WriteLatch(std::uint16_t value) {
    latch_ = value;
    irq_pending_ = true;
    UpdateInterruptLevel();
}

void Megasys1Machine::SendCommand(const MusicCommand& command) {
    if (command.Value == kStopCommand) {
        Reset();
        return;
    }
    if (command_sent_since_reset_) Reset();
    command_sent_since_reset_ = true;
    WriteLatch(static_cast<std::uint16_t>(command.Value));
}

bool Megasys1Machine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
