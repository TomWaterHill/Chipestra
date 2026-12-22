// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_nb1_machine.h"

#include <algorithm>
#include <string>
#include <utility>

NamcoNb1Machine::NamcoNb1Machine(const Config& config, std::vector<std::uint8_t> bios, std::vector<std::uint8_t> program, std::vector<std::uint8_t> samples)
    : config_(config), bios_(std::move(bios)), program_(std::move(program)), samples_(std::move(samples)),
      clock_converter_(kNativeRuntimeTickRateHz, ClockRate{config.mcuCycleHz}) {
    bios_.resize(kBiosSize, 0);
    program_.resize(kProgramSize, 0);
    samples_.resize(kSampleImageSize, 0);
}

NamcoNb1Machine::~NamcoNb1Machine() = default;

std::uint64_t NamcoNb1Machine::McuNowCycles() const { return cpu_->CyclesExecutedTotal(); }

void NamcoNb1Machine::SyncC352ToCpu() {
    SyncC352(std::min<std::uint64_t>(McuNowCycles() / kCyclesPerC352Sample, c352_block_end_samples_));
}

std::uint16_t NamcoNb1Machine::SharedWord(std::uint32_t mcu_address) const {
    const std::uint32_t o = (mcu_address - kMailbox) & ~1u;
    return static_cast<std::uint16_t>(shared_[o] | (shared_[o + 1] << 8));
}

void NamcoNb1Machine::SetSharedWord(std::uint32_t mcu_address, std::uint16_t value) {
    const std::uint32_t o = (mcu_address - kMailbox) & ~1u;
    shared_[o] = static_cast<std::uint8_t>(value);
    shared_[o + 1] = static_cast<std::uint8_t>(value >> 8);
}

std::uint16_t NamcoNb1Machine::ExternalRead(std::uint32_t address, std::uint16_t mask) {
    if (address >= 0x2000 && address < 0x3000) {
        SyncC352ToCpu();
        return static_cast<std::uint16_t>(c352_->Read((address - 0x2000) >> 1) & mask);
    }
    if (address >= kMailbox && address < kMailbox + shared_.size()) return static_cast<std::uint16_t>(SharedWord(address) & mask);
    for (const std::uint32_t base : config_.programBases) {
        if (base != 0 && address >= base && address < base + kProgramSize) {
            const std::uint32_t o = address - base;
            return static_cast<std::uint16_t>((program_[o] | (program_[o + 1] << 8)) & mask);
        }
    }
    return 0;
}

void NamcoNb1Machine::ExternalWrite(std::uint32_t address, std::uint16_t data, std::uint16_t mask) {
    if (address >= 0x2000 && address < 0x3000) {
        SyncC352ToCpu();
        const std::uint32_t offset = (address - 0x2000) >> 1;
        c352_->Write(offset, data, mask);
        if (write_observer_) write_observer_(offset, data, mask, McuNowCycles());
        return;
    }
    if (address >= kMailbox && address < kMailbox + shared_.size()) {
        const std::uint16_t old = SharedWord(address);
        SetSharedWord(address, static_cast<std::uint16_t>((old & ~mask) | (data & mask)));
    }
}

void NamcoNb1Machine::Initialize() {
    auto c352 = std::make_unique<C352DeviceAdapter>(config_.c352ClockHz, kC352Divider);
    c352_ = c352.get();
    c352_->SetRom(samples_);
    device_manager_.Add(std::move(c352));

    channels_.clear();
    for (std::uint32_t v = 0; v < C352DeviceAdapter::kVoices; ++v) {
        LogicalChannel channel;
        channel.Id = v;
        channel.DeviceName = "C352";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = config_.c352ClockHz / kC352Divider;
        channel.RoutingGain = 0.0f;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    c352_scratch_.assign(C352DeviceAdapter::kVoices, {});

    ResetState();
    RunBootWarmup();
}

void NamcoNb1Machine::CreateCpu() {
    cpu_ = std::make_unique<MameDerivedM37702Adapter>();
    cpu_->SetInternalRom(bios_);
    cpu_->SetExternalCallbacks([this](std::uint32_t addr, std::uint16_t mask) { return ExternalRead(addr, mask); },
                               [this](std::uint32_t addr, std::uint16_t data, std::uint16_t mask) { ExternalWrite(addr, data, mask); });
    // Port 6 selects which input the sound program reads from port 7; nothing is connected.
    cpu_->SetPortCallbacks(6, [this]() { return port6_; }, [this](std::uint8_t value) { port6_ = value; });
    cpu_->SetPortCallbacks(4, [this]() { return config_.port4; }, [](std::uint8_t) {});
    cpu_->SetPortCallbacks(7, []() { return std::uint8_t{0xff}; }, [](std::uint8_t) {});
    // The unused analog inputs read as half scale.
    for (int ch = 0; ch < 8; ++ch) cpu_->SetAnalogCallback(ch, []() { return std::uint16_t{0x80}; });

}

void NamcoNb1Machine::ResetState() {
    shared_.fill(std::uint8_t{0});
    CreateCpu();
    c352_->Reset();
    cpu_->Reset();
    cumulative_ticks_ = 0;
    cpu_cycles_done_ = 0;
    c352_samples_done_ = 0;
    c352_block_end_samples_ = 0;
    irq_pulses_ = 0;
    port6_ = 0;
    command_sent_since_reset_ = false;
}

void NamcoNb1Machine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoNb1Machine::Shutdown() {}

std::vector<LogicalChannel>& NamcoNb1Machine::LogicalChannels() { return channels_; }

void NamcoNb1Machine::SyncC352(std::uint64_t samples) {
    if (samples <= c352_samples_done_) return;
    c352_->Render(samples - c352_samples_done_, c352_scratch_);
    c352_samples_done_ = samples;
}

void NamcoNb1Machine::RunSlice(std::uint64_t sliceEndTicks) {
    // The board raises INT0 and INT2 of the MCU 60 times a second.
    const std::uint64_t pulses = config_.periodicIrqs ? sliceEndTicks / kIrqPeriodTicks : 0;
    if (pulses > irq_pulses_) {
        irq_pulses_ = pulses;
        cpu_->SetIrqLine(MameDerivedM37702Adapter::M37710_LINE_IRQ0, true);
        cpu_->SetIrqLine(MameDerivedM37702Adapter::M37710_LINE_IRQ2, true);
    }
    const std::uint64_t target = clock_converter_.TicksToCycles(EmuDuration(sliceEndTicks));
    while (cpu_cycles_done_ < target) {
        const std::uint64_t used = cpu_->Execute(target - cpu_cycles_done_);
        cpu_cycles_done_ += used;
        if (used == 0) break;
    }
    SyncC352(std::min<std::uint64_t>(cpu_cycles_done_ / kCyclesPerC352Sample, c352_block_end_samples_));
}

void NamcoNb1Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : c352_scratch_) buffer.clear();

    const std::uint64_t blockEnd = cumulative_ticks_ + duration.ticks;
    c352_block_end_samples_ = blockEnd * config_.mcuCycleHz / kNativeRuntimeTickRateHz / kCyclesPerC352Sample;
    while (cumulative_ticks_ < blockEnd) {
        cumulative_ticks_ = std::min<std::uint64_t>(cumulative_ticks_ + kSliceTicks, blockEnd);
        RunSlice(cumulative_ticks_);
    }
    SyncC352(c352_block_end_samples_);

    if (sink != nullptr) {
        for (std::uint32_t v = 0; v < C352DeviceAdapter::kVoices; ++v) {
            sink->WriteSamples(channels_[v].Id, c352_scratch_[v].data(), c352_scratch_[v].size());
        }
    }
    UpdateChannelRouting();
}

void NamcoNb1Machine::UpdateChannelRouting() {
    // Only the front pair is connected to the speakers; the ramped output volumes are 0-255.
    for (std::uint32_t v = 0; v < C352DeviceAdapter::kVoices; ++v) {
        const float left = static_cast<float>(c352_->VoiceVolume(v, 0)) / 256.0f;
        const float right = static_cast<float>(c352_->VoiceVolume(v, 1)) / 256.0f;
        LogicalChannel& channel = channels_[v];
        const float sum = left + right;
        channel.RoutingGain = sum;
        channel.InvertLeft = c352_->VoicePhaseInverted(v, 0);
        if (!channel.PanOverridden) channel.Pan = sum > 0.0f ? (right - left) / sum : 0.0f;
    }
}

void NamcoNb1Machine::RunBootWarmup() {
    for (std::uint64_t rendered = 0; rendered < config_.bootFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
    ApplyGameSetup();
}

void NamcoNb1Machine::ApplyGameSetup() {
    if (config_.setupWordAddress != 0) SetSharedWord(config_.setupWordAddress, config_.setupWordValue);
}

void NamcoNb1Machine::SendCommand(const MusicCommand& command) {
    // The sound program has no "silence everything" request that is reliable for every song: the Machine goes back to the
    // state after its start-up run once something has been requested.
    if (command_sent_since_reset_) Reset();
    if ((command.Auxiliary & kControlTrackBit) != 0) return;
    // A track that selects the first <driver><set> adds 0x100 to the request (System 11 requests go up to 0x1FF); a command
    // number above 0xFF (MusicCommand::High) is the request number itself.
    const std::uint16_t number = static_cast<std::uint16_t>(command.Value | (command.High << 8) | ((command.Auxiliary & 0x0F) == 1 ? 0x100 : 0));
    SetSharedWord(config_.requestSlot, static_cast<std::uint16_t>(kRequestFlag | number));
    command_sent_since_reset_ = true;
}

bool NamcoNb1Machine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    return command.Kind != MusicCommandKind::Wsg;
}

void NamcoNb1Machine::OnPanOverrideCleared(std::uint32_t) {}
