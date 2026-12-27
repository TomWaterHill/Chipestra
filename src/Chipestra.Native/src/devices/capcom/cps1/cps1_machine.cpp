// license:BSD-3-Clause
// copyright-holders:Paul Leaman
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/capcom/cps1.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/capcom/cps1/cps1_machine.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

Cps1Machine::Cps1Machine(std::vector<std::uint8_t> sound_rom, std::vector<std::uint8_t> oki_rom, Latches latches)
    : sound_rom_(std::move(sound_rom)),
      oki_rom_(std::move(oki_rom)),
      latches_(latches),
      clock_converter_(kNativeRuntimeTickRateHz, kZ80ClockRate),
      oki_converter_(kNativeRuntimeTickRateHz, kOkiClockRate) {
    sound_rom_.resize(kSoundRomSize, 0);
    oki_rom_.resize(kOkiRomSize, 0xFF);
}

Cps1Machine::~Cps1Machine() = default;

std::uint8_t Cps1Machine::Read(std::uint16_t address) {
    if (address < 0x8000) return sound_rom_[address];
    if (address < 0xC000) return sound_rom_[0x8000u + bank_ * 0x4000u + (address - 0x8000u)];
    if (address >= 0xD000 && address < 0xD800) return ram_[address - 0xD000];
    if (address == 0xF000 || address == 0xF001) {
        SyncSound(CurrentBlockCycles());
        return ym2151_->ReadStatus();
    }
    if (address == 0xF002) return oki_->Read();
    if (address == 0xF008) return latch_;
    if (address == 0xF00A) return fade_latch_;
    return 0x00;
}

void Cps1Machine::Write(std::uint16_t address, std::uint8_t value) {
    if (address >= 0xD000 && address < 0xD800) {
        ram_[address - 0xD000] = value;
    } else if (address == 0xF000) {
        SyncSound(CurrentBlockCycles());
        ym_address_ = value;
        ym2151_->WriteAddress(value);
    } else if (address == 0xF001) {
        SyncSound(CurrentBlockCycles());
        if (write_observer_) write_observer_(cpu_cycles_executed_ + cpu_->CyclesConsumedThisCall(), ym_address_, value);
        ym2151_->WriteData(value);
    } else if (address == 0xF002) {
        if (write_observer_) write_observer_(cpu_cycles_executed_ + cpu_->CyclesConsumedThisCall(), 0x100, value);
        oki_->Write(value);
    } else if (address == 0xF004) {
        bank_ = value & 1;
    } else if (address == 0xF006) {
        if ((value & 1) == 0) ++pin7_low_writes_;
    }
}

void Cps1Machine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));

    auto ym2151 = std::make_unique<Ym2151DeviceAdapter>([this](bool asserted) {
        cpu_->SetInputLine(Z80InputLine::Irq, asserted ? Z80InputLineState::Assert : Z80InputLineState::Clear);
    });
    ym2151_ = ym2151.get();
    device_manager_.Add(std::move(ym2151));

    auto oki = std::make_unique<Okim6295DeviceAdapter>(oki_rom_, Okim6295DeviceAdapter::Pin7::High);
    oki_ = oki.get();
    device_manager_.Add(std::move(oki));

    cpu_->SetMemoryCallbacks([this](std::uint16_t address) { return Read(address); },
                             [this](std::uint16_t address, std::uint8_t value) { Write(address, value); });
    cpu_->SetIoCallbacks([](std::uint8_t) -> std::uint8_t { return 0x00; }, [](std::uint8_t, std::uint8_t) {});

    channels_.clear();
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        LogicalChannel channel;
        channel.Id = kYm2151Base + ch;
        channel.DeviceName = "YM2151";
        channel.ChannelName = "FM" + std::to_string(ch + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kZ80ClockRate.hz / Ym2151DeviceAdapter::kInputClocksPerSample);
        channel.RoutingGain = 4.0f * kYm2151RouteGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t v = 0; v < Okim6295DeviceAdapter::kVoiceCount; ++v) {
        LogicalChannel channel;
        channel.Id = kOkiBase + v;
        channel.DeviceName = "OKIM6295";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kOkiClockRate.hz / oki_->Divisor());
        channel.RoutingGain = 2.0f * kOkiRouteGain;
        channels_.push_back(std::move(channel));
    }
    ym2151_scratch_.assign(Ym2151DeviceAdapter::kChannelCount, {});
    oki_scratch_.assign(Okim6295DeviceAdapter::kVoiceCount, {});

    ResetState();
    RunWarmup();
}

void Cps1Machine::ResetState() {
    ram_.fill(0);
    bank_ = 0;
    cpu_->Reset();
    ym2151_->Reset();
    oki_->Reset();
    latch_ = IdleLatch();
    fade_latch_ = IdleFadeLatch();
    latch_driven_by_test_ = false;
    ym_address_ = 0;
    pending_command_valid_ = false;
    pending_command_ = 0;
    command_sent_since_reset_ = false;
    cumulative_ticks_processed_ = 0;
    cpu_cycles_executed_ = 0;
    oki_clocks_rendered_ = 0;
    frames_delivered_ = 0;
    pin7_low_writes_ = 0;
    sound_sync_cursor_ = 0;
    block_base_cycles_ = 0;
    channels_registered_ = false;
}

void Cps1Machine::RunWarmup() {
    static_assert(kBootWarmupTicks % kWarmupChunkTicks == 0, "warm-up must be a whole number of render chunks");
    for (std::uint64_t rendered = 0; rendered < kBootWarmupTicks; rendered += kWarmupChunkTicks) {
        Render(EmuDuration{kWarmupChunkTicks}, nullptr);
    }
}

void Cps1Machine::Reset() {
    ResetState();
    RunWarmup();
}

void Cps1Machine::Shutdown() {}

std::vector<LogicalChannel>& Cps1Machine::LogicalChannels() { return channels_; }

std::uint64_t Cps1Machine::FrameEndTicks(std::uint64_t frame) const {
    return frame * kPixelsPerFrame * kNativeRuntimeTickRateHz / kPixelClockHz;
}

void Cps1Machine::SyncSound(std::uint64_t cpu_cycle_mark) {
    if (cpu_cycle_mark <= sound_sync_cursor_) return;
    const std::uint64_t delta = cpu_cycle_mark - sound_sync_cursor_;
    sound_sync_cursor_ = cpu_cycle_mark;
    ym2151_->Render(delta, ym2151_scratch_);  // the YM2151 runs from the Z80's clock
}

void Cps1Machine::RunCpuUpToTicks(std::uint64_t absoluteTicks) {
    const std::uint64_t targetCycles = clock_converter_.TicksToCycles(EmuDuration(absoluteTicks));
    if (targetCycles > cpu_cycles_executed_) {
        cpu_->Execute(targetCycles - cpu_cycles_executed_);
        const std::uint64_t consumed = cpu_->CyclesConsumedThisCall();
        cpu_cycles_executed_ += consumed;
        block_base_cycles_ += consumed;
    }
    // The M6295 follows in the same steps, so that a command written by the Z80 starts at the right time.
    const std::uint64_t okiTarget = oki_converter_.TicksToCycles(EmuDuration(absoluteTicks));
    if (okiTarget > oki_clocks_rendered_) {
        oki_->Render(okiTarget - oki_clocks_rendered_, oki_scratch_);
        oki_clocks_rendered_ = okiTarget;
    }
}

void Cps1Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : ym2151_scratch_) buffer.clear();
    for (std::vector<float>& buffer : oki_scratch_) buffer.clear();
    sound_sync_cursor_ = 0;
    block_base_cycles_ = 0;

    // Short steps keep the M6295 within 1/4 ms of the Z80.
    constexpr std::uint64_t kStepTicks = 48;
    const std::uint64_t end = cumulative_ticks_processed_ + duration.ticks;
    while (cumulative_ticks_processed_ < end) {
        const std::uint64_t nextFrame = FrameEndTicks(frames_delivered_ + 1);
        const std::uint64_t stop = std::min({end, nextFrame, cumulative_ticks_processed_ + kStepTicks});
        RunCpuUpToTicks(stop);
        cumulative_ticks_processed_ = stop;
        if (stop == nextFrame) {
            if (!latch_driven_by_test_) {
                latch_ = pending_command_valid_ ? pending_command_ : IdleLatch();
                fade_latch_ = pending_command_valid_ ? 0x00 : IdleFadeLatch();
            }
            pending_command_valid_ = false;
            ++frames_delivered_;
        }
    }
    SyncSound(block_base_cycles_);
    UpdateChannelRouting();

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
            sink->WriteSamples(channels_[kYm2151Base + ch].Id, ym2151_scratch_[ch].data(), ym2151_scratch_[ch].size());
        }
        for (std::uint32_t v = 0; v < Okim6295DeviceAdapter::kVoiceCount; ++v) {
            sink->WriteSamples(channels_[kOkiBase + v].Id, oki_scratch_[v].data(), oki_scratch_[v].size());
        }
    }
}

void Cps1Machine::UpdateChannelRouting() {
    // The board is mono: each enabled output of a YM2151 channel adds to both speakers at the route gain.
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        const int outputs = (ym2151_->ChannelOutputsLeft(ch) ? 1 : 0) + (ym2151_->ChannelOutputsRight(ch) ? 1 : 0);
        channels_[kYm2151Base + ch].RoutingGain = 2.0f * kYm2151RouteGain * static_cast<float>(outputs);
    }
}

void Cps1Machine::SendCommand(const MusicCommand& command) {
    // A new song (and the Music Stop track, command 0xFF, the idle value) starts from a Reset(), which silences both
    // chips.
    if (command.Value == kIdleLatchValue) {
        Reset();
        return;
    }
    if (command_sent_since_reset_) Reset();
    pending_command_ = command.Value;
    pending_command_valid_ = true;
    command_sent_since_reset_ = true;
}

bool Cps1Machine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
