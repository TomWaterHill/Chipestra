// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "segapcm_board_machine.h"

#include "resource_resolver.h"

#include <algorithm>
#include <string>
#include <utility>

namespace {
constexpr std::uint32_t kFm = Ym2151DeviceAdapter::kChannelCount;
constexpr std::uint32_t kVoices = SegaPcmDeviceAdapter::kVoiceCount;
}

std::unique_ptr<IMachine> SegaPcmBoardMachine::Create(const SegaPcmBoardConfig& config, const MachineResources& resources) {
    std::vector<std::uint8_t> z80Rom;
    if (const ResolvedResource* soundcpu = resources.Find("soundcpu")) {
        z80Rom.assign(soundcpu->Data(), soundcpu->Data() + std::min<std::size_t>(soundcpu->Size(), OutRunMemoryMap::kRomSize));
    }
    std::array<const ResolvedResource*, kMaxPcmSockets> sockets{};
    std::size_t used = 0;
    for (std::size_t i = 0; i < sockets.size(); ++i) {
        sockets[i] = resources.Find(("pcm" + std::to_string(i + 1)).c_str());
        if (sockets[i] != nullptr) used = i + 1;
    }
    // The sample space is the next power of two that holds the sockets; empty places read 0xFF.
    std::size_t size = config.pcmSocketPitch;
    while (size < used * config.pcmSocketPitch) size *= 2;
    std::vector<std::uint8_t> pcmRom(used == 0 ? 0 : size, 0xFF);
    for (std::size_t i = 0; i < used; ++i) {
        if (sockets[i] == nullptr || sockets[i]->Size() == 0) continue;
        const std::size_t length = std::min<std::size_t>(sockets[i]->Size(), config.pcmSocketPitch);
        for (std::size_t at = 0; at + length <= config.pcmSocketPitch; at += length) {
            std::copy_n(sockets[i]->Data(), length, pcmRom.begin() + i * config.pcmSocketPitch + at);
        }
    }
    return std::make_unique<SegaPcmBoardMachine>(config, std::move(z80Rom), std::move(pcmRom));
}

SegaPcmBoardMachine::SegaPcmBoardMachine(const SegaPcmBoardConfig& config, std::vector<std::uint8_t> z80Rom,
                                         std::vector<std::uint8_t> pcmRom)
    : config_(config),
      z80_rom_(std::move(z80Rom)),
      pcm_rom_(std::move(pcmRom)),
      clock_converter_(kNativeRuntimeTickRateHz, ClockRate{config.cpuClockHz}) {}

void SegaPcmBoardMachine::Initialize() {
    memory_map_.LoadRom(z80_rom_.data(), z80_rom_.size());
    channels_.clear();
    for (std::uint32_t i = 0; i < kFm + kVoices; ++i) {
        const bool fm = i < kFm;
        LogicalChannel channel;
        channel.Id = i;
        channel.DeviceName = fm ? "YM2151" : "315-5218";
        channel.ChannelName = (fm ? "FM " : "PCM ") + std::to_string(fm ? i + 1 : i - kFm + 1);
        // The YM2151 puts out one sample per 64 input clocks, the SegaPCM one per 128.
        channel.NativeSampleRate = static_cast<decltype(channel.NativeSampleRate)>(
            (config_.cpuClockHz + (fm ? 32 : 64)) / (fm ? 64 : 128));
        channel.RoutingGain = fm ? kYm2151RoutingGain : kSegaPcmRoutingGain;
        channels_.push_back(std::move(channel));
    }
    Reset();
}

void SegaPcmBoardMachine::Reset() {
    device_manager_ = std::make_unique<DeviceManager>();
    auto z80 = std::make_unique<MameDerivedZ80Adapter>();
    z80_ = z80.get();
    device_manager_->Add(std::move(z80));
    auto ym2151 = std::make_unique<Ym2151DeviceAdapter>([this](bool asserted) {
        if (config_.timerIrqWired) {
            z80_->SetInputLine(Z80InputLine::Irq, asserted ? Z80InputLineState::Assert : Z80InputLineState::Clear);
        }
    });
    ym2151_ = ym2151.get();
    device_manager_->Add(std::move(ym2151));
    auto segapcm = std::make_unique<SegaPcmDeviceAdapter>(pcm_rom_, config_.pcmBank);
    segapcm_ = segapcm.get();
    device_manager_->Add(std::move(segapcm));

    // Work RAM is cleared, as at power-on.
    for (std::uint32_t address = OutRunMemoryMap::kRamStart; address < 0x10000; ++address) {
        memory_map_.Write8(static_cast<std::uint16_t>(address), 0x00);
    }
    z80_->SetMemoryCallbacks(
        [this](std::uint16_t address) {
            if ((address & 0xF800) == OutRunMemoryMap::kSegaPcmStart) {
                SyncSoundDevices(slice_start_ + z80_->CyclesConsumedThisCall());
                return segapcm_->ReadRegister(static_cast<std::uint8_t>(address));
            }
            return memory_map_.Read8(address);
        },
        [this](std::uint16_t address, std::uint8_t value) {
            if ((address & 0xF800) == OutRunMemoryMap::kSegaPcmStart) {
                SyncSoundDevices(slice_start_ + z80_->CyclesConsumedThisCall());
                if (observer_) observer_(BusEvent{'P', static_cast<std::uint8_t>(address), value});
                segapcm_->WriteRegister(static_cast<std::uint8_t>(address), value);
                const std::uint8_t reg = address & 0x87;
                if (reg == 0x02 || reg == 0x03) ApplyPcmRouting((address >> 3) & 0x0F, true);
                return;
            }
            memory_map_.Write8(address, value);
        });
    z80_->SetIoCallbacks(
        [this](std::uint8_t port) -> std::uint8_t {
            if ((port & 0xC0) == 0x40) {
                z80_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Clear);
                if (observer_) observer_(BusEvent{'L', 0, latched_value_});
                return latched_value_;
            }
            if ((port & 0xC0) == 0x00) {
                SyncSoundDevices(slice_start_ + z80_->CyclesConsumedThisCall());
                return ym2151_->ReadStatus();
            }
            return 0xFF;
        },
        [this](std::uint8_t port, std::uint8_t value) {
            if ((port & 0xC0) != 0x00) return;
            SyncSoundDevices(slice_start_ + z80_->CyclesConsumedThisCall());
            if ((port & 0x01) == 0) {
                ym2151_address_ = value;
                ym2151_->WriteAddress(value);
            } else {
                if (observer_) observer_(BusEvent{'Y', ym2151_address_, value});
                ym2151_->WriteData(value);
                if ((ym2151_address_ & 0xF8) == 0x20) ApplyYm2151Routing(ym2151_address_ & 0x07, true);
            }
        });

    ym_scratch_.assign(kFm, {});
    pcm_scratch_.assign(kVoices, {});
    z80_->Reset();
    ym2151_->Reset();
    segapcm_->Reset();
    ym2151_address_ = 0;
    latched_value_ = 0;
    command_sent_ = false;
    ticks_processed_ = 0;
    cycles_executed_ = 0;
    pending_ = false;
    next_write_ = config_.period;
    slot_ = 0;
    channels_registered_ = false;
    for (std::uint32_t i = 0; i < kFm; ++i) ApplyYm2151Routing(i, false);
    for (std::uint32_t v = 0; v < kVoices; ++v) ApplyPcmRouting(v, false);
    Render(EmuDuration{config_.bootWarmupFrames}, nullptr);
}

void SegaPcmBoardMachine::Shutdown() {}

std::vector<LogicalChannel>& SegaPcmBoardMachine::LogicalChannels() { return channels_; }

void SegaPcmBoardMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    render_sink_ = sink;
    for (std::vector<float>& buffer : ym_scratch_) buffer.clear();
    for (std::vector<float>& buffer : pcm_scratch_) buffer.clear();

    ticks_processed_ += duration.ticks;
    const std::uint64_t target = clock_converter_.TicksToCycles(EmuDuration(ticks_processed_));
    const std::uint64_t cycles = target > cycles_executed_ ? target - cycles_executed_ : 0;
    sync_cursor_ = 0;
    std::uint64_t done = 0;
    while (done < cycles) {
        slice_start_ = done;
        RunMainProcessor(cycles_executed_ + done);
        z80_->Execute(std::min(kRunSliceCycles, cycles - done));
        done += z80_->CyclesConsumedThisCall();
        SyncSoundDevices(done);
    }
    cycles_executed_ += done;
    slice_start_ = done;

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < kFm; ++ch) {
            sink->WriteSamples(channels_[ch].Id, ym_scratch_[ch].data(), ym_scratch_[ch].size());
        }
        for (std::uint32_t v = 0; v < kVoices; ++v) {
            sink->WriteSamples(channels_[kFm + v].Id, pcm_scratch_[v].data(), pcm_scratch_[v].size());
        }
    }
    render_sink_ = nullptr;
}

void SegaPcmBoardMachine::RunMainProcessor(std::uint64_t cycles) {
    if (mainProcessorOff_ || config_.period == 0 || cycles < next_write_) return;
    std::uint8_t value = 0x00;
    if (slot_ == 0) value = pending_ ? pending_command_ : config_.idle;
    WriteLatch(value);
    if (++slot_ < config_.slots) {
        next_write_ += config_.slotCycles;
        return;
    }
    pending_ = false;
    next_write_ += config_.period - config_.slotCycles * (config_.slots - 1);
    slot_ = 0;
}

void SegaPcmBoardMachine::SyncSoundDevices(std::uint64_t cycleMark) {
    if (cycleMark <= sync_cursor_) return;
    const std::uint64_t delta = cycleMark - sync_cursor_;
    sync_cursor_ = cycleMark;
    ym2151_->Render(delta, ym_scratch_);
    // The adapter counts a 16 MHz master clock of 512 per sample: four per input clock of the chip.
    segapcm_->Render(delta * 4, pcm_scratch_);
}

void SegaPcmBoardMachine::ApplyYm2151Routing(std::uint32_t ch, bool mark) {
    const bool left = ym2151_->ChannelOutputsLeft(ch);
    const bool right = ym2151_->ChannelOutputsRight(ch);
    const float gain = kYm2151RoutingGain * static_cast<float>((left ? 1 : 0) + (right ? 1 : 0));
    const float pan = (left == right) ? 0.0f : (left ? -1.0f : 1.0f);
    LogicalChannel& channel = channels_[ch];
    const bool changed = gain != routing_[ch][0] || pan != routing_[ch][1];
    routing_[ch] = {gain, pan};
    channel.RoutingGain = gain;
    if (!channel.PanOverridden) channel.Pan = pan;
    if (changed && mark && render_sink_ != nullptr) {
        render_sink_->AddRoutingEvent(channel.Id, ym_scratch_[ch].size(), gain, pan);
    }
}

void SegaPcmBoardMachine::ApplyPcmRouting(std::uint32_t voice, bool mark) {
    const int left = segapcm_->VoiceVolumeLeft(voice);
    const int right = segapcm_->VoiceVolumeRight(voice);
    const int sum = left + right;
    const float gain = kSegaPcmRoutingGain * (static_cast<float>(sum) / 256.0f);
    const float pan = sum > 0 ? static_cast<float>(right - left) / static_cast<float>(sum) : 0.0f;
    const std::uint32_t index = kFm + voice;
    LogicalChannel& channel = channels_[index];
    const bool changed = gain != routing_[index][0] || pan != routing_[index][1];
    routing_[index] = {gain, pan};
    channel.RoutingGain = gain;
    if (!channel.PanOverridden) channel.Pan = pan;
    if (changed && mark && render_sink_ != nullptr) {
        render_sink_->AddRoutingEvent(channel.Id, pcm_scratch_[voice].size(), gain, pan);
    }
}

void SegaPcmBoardMachine::SendCommand(const MusicCommand& command) {
    if (command_sent_) Reset();
    command_sent_ = true;
    if (config_.period == 0) {
        WriteLatch(command.Value);
    } else {
        pending_command_ = command.Value;
        pending_ = true;
    }
}

void SegaPcmBoardMachine::WriteLatch(std::uint8_t value) {
    latched_value_ = value;
    z80_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Assert);
}
