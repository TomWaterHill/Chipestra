// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "devices/sega/spaceharrier/spaceharrier_machine.h"

#include <string>
#include <utility>

namespace {

constexpr std::uint16_t kRomEnd = 0x8000;
constexpr std::uint16_t kRamStart = 0xC000;
constexpr std::uint16_t kRamSize = 0x0800;  // mirrored once at +0x0800 (0xC000-0xCFFF)

// Z80 I/O: port 0x40 (mirror 0x3F) is the sound latch.
bool IsLatchPort(std::uint8_t port) { return (port & 0xC0) == 0x40; }

}  // namespace

SpaceHarrierMachine::SpaceHarrierMachine(std::vector<std::uint8_t> z80_rom, std::vector<std::uint8_t> pcm_rom,
                             std::uint64_t warmup_frames)
    : z80_rom_(std::move(z80_rom)),
      pcm_rom_(std::move(pcm_rom)),
      warmup_frames_(warmup_frames),
      clock_converter_(kNativeRuntimeTickRateHz, kZ80ClockRate) {}

std::uint64_t SpaceHarrierMachine::CurrentCycle() const {
    return block_base_cycles_ + z80_->CyclesConsumedThisCall();
}

std::uint8_t SpaceHarrierMachine::ReadMemory(std::uint16_t address) {
    if (address < kRomEnd) {
        return address < z80_rom_.size() ? z80_rom_[address] : std::uint8_t{0xFF};
    }
    if (address >= kRamStart && address < 0xD000) {
        return ram_[address & (kRamSize - 1)];
    }
    if (address >= 0xD000 && address < 0xE000) {
        // YM2203 status (bit 0 of the address selects status/data; reads of
        // either return the status byte, as ym2203_device::read does for the
        // SSG data port only when the address register is below 0x10).
        SyncSoundDevices(z80_->CyclesConsumedThisCall());
        return (address & 1) == 0 ? ym2203_->ReadStatus() : ym2203_->ReadData();
    }
    if (address >= 0xE000 && address < 0xF000) {
        SyncSoundDevices(z80_->CyclesConsumedThisCall());
        return segapcm_->ReadRegister(static_cast<std::uint8_t>(address & 0xFF));
    }
    return 0xFF;  // unmap_value_high
}

void SpaceHarrierMachine::WriteMemory(std::uint16_t address, std::uint8_t value) {
    if (address >= kRamStart && address < 0xD000) {
        ram_[address & (kRamSize - 1)] = value;
        return;
    }
    if (address >= 0xD000 && address < 0xE000) {
        SyncSoundDevices(z80_->CyclesConsumedThisCall());
        if ((address & 1) == 0) {
            ym_address_ = value;
            ym2203_->WriteAddress(value);
            if (bus_observer_) {
                bus_observer_({BusEvent::Kind::YmAddress, CurrentCycle(), 0, value});
            }
        } else {
            ym2203_->WriteData(value);
            if (bus_observer_) {
                bus_observer_({BusEvent::Kind::YmData, CurrentCycle(), ym_address_, value});
            }
        }
        return;
    }
    if (address >= 0xE000 && address < 0xF000) {
        SyncSoundDevices(z80_->CyclesConsumedThisCall());
        segapcm_->WriteRegister(static_cast<std::uint8_t>(address & 0xFF), value);
        if (bus_observer_) {
            bus_observer_({BusEvent::Kind::PcmWrite, CurrentCycle(), static_cast<std::uint8_t>(address & 0xFF), value});
        }
    }
    // ROM and unmapped writes are dropped.
}

std::uint8_t SpaceHarrierMachine::ReadPort(std::uint8_t port) {
    if (IsLatchPort(port)) {
        const std::uint8_t value = command_interface_->ReadLatchAndClearNmi();
        if (bus_observer_) {
            bus_observer_({BusEvent::Kind::LatchRead, CurrentCycle(), 0, value});
        }
        return value;
    }
    return 0xFF;
}

void SpaceHarrierMachine::WritePort(std::uint8_t /*port*/, std::uint8_t /*value*/) {
    // Nothing is mapped for writing on the I/O bus of this board.
}

std::uint8_t SpaceHarrierMachine::ReadMemoryForTest(std::uint16_t address) const {
    if (address >= kRamStart && address < 0xD000) {
        return ram_[address & (kRamSize - 1)];
    }
    if (address < kRomEnd && address < z80_rom_.size()) {
        return z80_rom_[address];
    }
    return 0xFF;
}

void SpaceHarrierMachine::Initialize() {
    auto z80 = std::make_unique<MameDerivedZ80Adapter>();
    z80_ = z80.get();
    device_manager_.Add(std::move(z80));

    z80_->SetMemoryCallbacks([this](std::uint16_t addr) { return ReadMemory(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { WriteMemory(addr, value); });
    z80_->SetIoCallbacks([this](std::uint8_t port) { return ReadPort(port); },
                         [this](std::uint8_t port, std::uint8_t value) { WritePort(port, value); });

    command_interface_ = std::make_unique<XBoardCommandInterface>(*z80_);

    // The YM2203's IRQ pin is the Z80 INT line.
    auto ym2203 = std::make_unique<Ym2203DeviceAdapter>([this](bool asserted) {
        z80_->SetInputLine(Z80InputLine::Irq, asserted ? Z80InputLineState::Assert : Z80InputLineState::Clear);
    });
    ym2203_ = ym2203.get();
    device_manager_.Add(std::move(ym2203));

    auto segapcm = std::make_unique<SegaPcmDiscreteDeviceAdapter>(std::move(pcm_rom_));
    segapcm_ = segapcm.get();
    device_manager_.Add(std::move(segapcm));

    channels_.clear();
    for (std::uint32_t ch = 0; ch < Ym2203DeviceAdapter::kFmChannelCount; ++ch) {
        LogicalChannel channel;
        channel.Id = ch;
        channel.DeviceName = "YM2203";
        channel.ChannelName = "FM " + std::to_string(ch + 1);
        channel.NativeSampleRate = Ym2203DeviceAdapter::kOutputSampleRateHz;
        channel.RoutingGain = kYm2203FmRoutingGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t ch = 0; ch < Ym2203DeviceAdapter::kSsgChannelCount; ++ch) {
        LogicalChannel channel;
        channel.Id = Ym2203DeviceAdapter::kFmChannelCount + ch;
        channel.DeviceName = "YM2203";
        channel.ChannelName = "SSG " + std::to_string(ch + 1);
        channel.NativeSampleRate = Ym2203DeviceAdapter::kOutputSampleRateHz;
        channel.RoutingGain = kYm2203SsgRoutingGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t v = 0; v < SegaPcmDiscreteDeviceAdapter::kVoiceCount; ++v) {
        LogicalChannel channel;
        channel.Id = Ym2203DeviceAdapter::kChannelCount + v;
        channel.DeviceName = "SegaPCM (TTL)";
        channel.ChannelName = "PCM " + std::to_string(v + 1);
        channel.NativeSampleRate = SegaPcmDiscreteDeviceAdapter::kOutputSampleRateHz;
        channel.RoutingGain = kSegaPcmRoutingGain;
        channels_.push_back(std::move(channel));
    }
    ym_scratch_.assign(Ym2203DeviceAdapter::kChannelCount, {});
    pcm_scratch_.assign(SegaPcmDiscreteDeviceAdapter::kVoiceCount, {});

    StartDevices();
}

void SpaceHarrierMachine::StartDevices() {
    ram_.fill(0);
    z80_->Reset();
    ym2203_->Reset();
    segapcm_->Reset();
    channels_registered_ = false;
    command_sent_since_reset_ = false;
    cumulative_ticks_processed_ = 0;
    cumulative_cycles_executed_ = 0;
    block_base_cycles_ = 0;
    sound_sync_cursor_ = 0;
    // Run the driver's boot sequence before returning so SendCommand() is safe
    // right afterwards (see kBootWarmupFrames).
    if (warmup_frames_ > 0) {
        Render(EmuDuration{warmup_frames_}, nullptr);
    }
}

void SpaceHarrierMachine::Reset() { StartDevices(); }

void SpaceHarrierMachine::Shutdown() {}

std::vector<LogicalChannel>& SpaceHarrierMachine::LogicalChannels() { return channels_; }

void SpaceHarrierMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            // The loaded game's sink lives as long as the game, and a restart from power-on (a new track) clears
            // channels_registered_ again: register only what the sink does not have yet.
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : ym_scratch_) {
        buffer.clear();
    }
    for (std::vector<float>& buffer : pcm_scratch_) {
        buffer.clear();
    }

    cumulative_ticks_processed_ += duration.ticks;
    const std::uint64_t targetCumulativeCycles =
        clock_converter_.TicksToCycles(EmuDuration(cumulative_ticks_processed_));
    const std::uint64_t cycles =
        targetCumulativeCycles > cumulative_cycles_executed_ ? targetCumulativeCycles - cumulative_cycles_executed_ : 0;
    // A timer interrupt reaches the Z80 when the YM2203 is next advanced, so a board whose driver
    // restarts the timer in its handler is run in short slices.
    std::uint64_t done = 0;
    do {
        const std::uint64_t slice =
            run_slice_cycles_ != 0 && run_slice_cycles_ < cycles - done ? run_slice_cycles_ : cycles - done;
        block_base_cycles_ = cumulative_cycles_executed_;
        sound_sync_cursor_ = 0;
        z80_->Execute(slice);
        const std::uint64_t consumed = z80_->CyclesConsumedThisCall();
        SyncSoundDevices(consumed > slice ? consumed : slice);
        cumulative_cycles_executed_ += consumed;
        done += run_slice_cycles_ != 0 && consumed < slice ? slice : consumed;
    } while (run_slice_cycles_ != 0 && done < cycles);

    UpdateChannelStereoRouting();

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < Ym2203DeviceAdapter::kChannelCount; ++ch) {
            sink->WriteSamples(channels_[ch].Id, ym_scratch_[ch].data(), ym_scratch_[ch].size());
        }
        for (std::uint32_t v = 0; v < SegaPcmDiscreteDeviceAdapter::kVoiceCount; ++v) {
            sink->WriteSamples(channels_[Ym2203DeviceAdapter::kChannelCount + v].Id, pcm_scratch_[v].data(),
                               pcm_scratch_[v].size());
        }
    }
}

void SpaceHarrierMachine::UpdateChannelStereoRouting() {
    for (std::uint32_t v = 0; v < SegaPcmDiscreteDeviceAdapter::kVoiceCount; ++v) {
        const int left = segapcm_->VoiceVolumeLeft(v);
        const int right = segapcm_->VoiceVolumeRight(v);
        LogicalChannel& channel = channels_[Ym2203DeviceAdapter::kChannelCount + v];
        const int sum = left + right;
        channel.RoutingGain = kSegaPcmRoutingGain * (static_cast<float>(sum) / 256.0f);
        if (!channel.PanOverridden) {
            channel.Pan = sum > 0 ? static_cast<float>(right - left) / static_cast<float>(sum) : 0.0f;
        }
    }
}

void SpaceHarrierMachine::SyncSoundDevices(std::uint64_t z80CycleMark) {
    if (z80CycleMark <= sound_sync_cursor_) {
        return;
    }
    const std::uint64_t delta = z80CycleMark - sound_sync_cursor_;
    sound_sync_cursor_ = z80CycleMark;
    // The YM2203 and the SegaPCM both run at the Z80 clock.
    ym2203_->Render(delta, ym_scratch_);
    segapcm_->Render(delta, pcm_scratch_);
}

void SpaceHarrierMachine::SendCommand(const MusicCommand& command) {
    // This driver has no command that silences everything at once, so a stop - and any new command after an
    // earlier one - starts from a Reset(), which silences both chips without rendering. The very first
    // command after Initialize()/Reset() needs no reset. Channel Mute/Gain/Pan live in channels_, which
    // Reset() does not touch.
    if (command.Value == 0x00) {
        StartDevices();
        return;
    }
    if (command_sent_since_reset_) {
        StartDevices();
    }
    command_sent_since_reset_ = true;
    command_interface_->Send(command);
}
