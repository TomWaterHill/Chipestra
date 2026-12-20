// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_system86_machine.h"

#include <algorithm>
#include <string>
#include <utility>

namespace {
constexpr std::uint16_t kCus30Start = 0x1000;
constexpr std::uint16_t kCus30End = 0x13FF;
constexpr std::uint16_t kRamStart = 0x1400;
constexpr std::uint16_t kRamEnd = 0x1FFF;
constexpr std::uint16_t kSubRomStart = 0x4000;
constexpr std::uint16_t kInternalRomStart = 0xF000;
// The MCU executes 64 cycles in one CUS30 sample (1.536MHz / 24kHz).
constexpr std::uint64_t kMcuCyclesPerCus30Sample = 64;
// The volume of a sample: three resistors, the 22000 ohm one always on.
constexpr int kPcmVolumeTable[4] = {26, 84, 200, 258};
}  // namespace

NamcoSystem86Machine::NamcoSystem86Machine(Board board, std::vector<std::uint8_t> internal_rom, std::vector<std::uint8_t> sub_rom,
                                           std::vector<std::uint8_t> pcm_rom)
    : board_(board),
      ym2151_base_(board == Board::GenpeiTomaDen ? 0x2800 : 0x2000),
      internal_rom_(std::move(internal_rom)),
      sub_rom_(std::move(sub_rom)),
      pcm_rom_(std::move(pcm_rom)),
      mcu_clock_converter_(kNativeRuntimeTickRateHz, kMcuClockRate) {
    internal_rom_.resize(kInternalRomSize, 0);
    sub_rom_.resize(kSubRomSize, 0);
    pcm_rom_.resize(kPcmRomSize, 0);
}

NamcoSystem86Machine::~NamcoSystem86Machine() = default;

std::uint64_t NamcoSystem86Machine::McuNowCycles() const { return mcu_cycles_done_ + mcu_->CyclesConsumedThisCall(); }

void NamcoSystem86Machine::SyncAllToMcu() {
    const std::uint64_t now = McuNowCycles();
    SyncCus30(std::min<std::uint64_t>(now / kMcuCyclesPerCus30Sample, cus30_block_end_samples_));
    SyncYm2151(std::min<std::uint64_t>(now * kYm2151ClockRate.hz / kMcuClockRate.hz, ym2151_block_end_clocks_));
}

std::uint8_t NamcoSystem86Machine::McuRead(std::uint16_t address) {
    if (address >= kCus30Start && address <= kCus30End) {
        SyncAllToMcu();
        return cus30_->Read8(static_cast<std::uint16_t>(address - kCus30Start));
    }
    if (address >= kRamStart && address <= kRamEnd) return ram_[address - kRamStart];
    if (address == ym2151_base_ || address == ym2151_base_ + 1) {
        SyncAllToMcu();
        return ym2151_->ReadStatus();
    }
    // The input ports and the DIP switch rows: nothing pressed, factory settings.
    if (address >= ym2151_base_ + 0x20u && address <= ym2151_base_ + 0x31u) return 0xFF;
    if (address >= kSubRomStart && address < kSubRomStart + kSubRomSize) return sub_rom_[address - kSubRomStart];
    if (address >= kInternalRomStart) return internal_rom_[address - kInternalRomStart];
    return 0x00;  // unmapped
}

void NamcoSystem86Machine::McuWrite(std::uint16_t address, std::uint8_t value) {
    if (address >= kCus30Start && address <= kCus30End) {
        SyncAllToMcu();
        cus30_->Write8(static_cast<std::uint16_t>(address - kCus30Start), value);
        if (write_observer_) write_observer_(false, static_cast<std::uint16_t>(address - kCus30Start), value, McuNowCycles());
        return;
    }
    if (address >= kRamStart && address <= kRamEnd) {
        ram_[address - kRamStart] = value;
        return;
    }
    if (address == ym2151_base_ || address == ym2151_base_ + 1) {
        SyncAllToMcu();
        if (address == ym2151_base_) ym2151_->WriteAddress(value); else ym2151_->WriteData(value);
        if (write_observer_) write_observer_(true, static_cast<std::uint16_t>(address - ym2151_base_), value, McuNowCycles());
    }
}

void NamcoSystem86Machine::Initialize() {
    auto mcu = std::make_unique<MameDerivedHd63701Adapter>();
    mcu_ = mcu.get();
    device_manager_.Add(std::move(mcu));
    auto cus30 = std::make_unique<Cus30DeviceAdapter>();
    cus30_ = cus30.get();
    cus30_->Configure(static_cast<std::uint32_t>(kCus30ClockRate.hz), true);
    device_manager_.Add(std::move(cus30));
    auto ym2151 = std::make_unique<Ym2151DeviceAdapter>([](bool) {});
    ym2151_ = ym2151.get();
    device_manager_.Add(std::move(ym2151));

    mcu_->SetPort1Callbacks([]() -> std::uint8_t { return 0xFF; }, nullptr);
    mcu_->SetPort2Callbacks([]() -> std::uint8_t { return 0xFF; }, nullptr);
    mcu_->SetMemoryCallbacks([this](std::uint16_t addr) { return McuRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { McuWrite(addr, value); });

    channels_.clear();
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        LogicalChannel channel;
        channel.Id = kYm2151Base + ch;
        channel.DeviceName = "YM2151";
        channel.ChannelName = "FM" + std::to_string(ch + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kYm2151ClockRate.hz / Ym2151DeviceAdapter::kInputClocksPerSample);
        channel.RoutingGain = kYm2151RoutingGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
        LogicalChannel channel;
        channel.Id = kCus30Base + v;
        channel.DeviceName = "CUS30";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kCus30ClockRate.hz / Cus30DeviceAdapter::kInputClocksPerSample) * cus30_->OutputSamplesPerClock();
        channel.RoutingGain = kCus30RoutingGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t v = 0; v < kPcmVoiceCount; ++v) {
        LogicalChannel channel;
        channel.Id = kPcmBase + v;
        channel.DeviceName = "63701X";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = kPcmRateHz;
        channel.RoutingGain = kPcmRoutingGain;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    cus30_scratch_.assign(Cus30DeviceAdapter::kVoiceCount, {});
    ym2151_scratch_.assign(Ym2151DeviceAdapter::kChannelCount, {});

    ResetState();
    RunBootWarmup();
}

void NamcoSystem86Machine::ResetState() {
    ram_.fill(0);
    cus30_->Reset();
    ym2151_->Reset();
    mcu_->ClearInternalRam();
    mcu_->ClearPowerOnState();
    mcu_->Reset();
    cumulative_ticks_ = 0;
    mcu_cycles_done_ = 0;
    cus30_samples_done_ = 0;
    cus30_block_end_samples_ = 0;
    ym2151_clocks_done_ = 0;
    ym2151_block_end_clocks_ = 0;
    pcm_samples_done_ = 0;
    vblank_pulses_ = 0;
    command_sent_since_reset_ = false;
    repeated_request_ = -1;
    pcm_.fill(PcmVoice{});
}

void NamcoSystem86Machine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoSystem86Machine::Shutdown() {}

std::vector<LogicalChannel>& NamcoSystem86Machine::LogicalChannels() { return channels_; }

void NamcoSystem86Machine::SyncCus30(std::uint64_t samples) {
    if (samples <= cus30_samples_done_) return;
    cus30_->Render(samples - cus30_samples_done_, cus30_scratch_);
    cus30_samples_done_ = samples;
}

void NamcoSystem86Machine::SyncYm2151(std::uint64_t clocks) {
    if (clocks <= ym2151_clocks_done_) return;
    ym2151_->Render(clocks - ym2151_clocks_done_, ym2151_scratch_);
    ym2151_clocks_done_ = clocks;
}

void NamcoSystem86Machine::SyncPcm(std::uint64_t samples) {
    if (samples <= pcm_samples_done_) return;
    const std::uint64_t count = samples - pcm_samples_done_;
    for (std::uint32_t v = 0; v < kPcmVoiceCount; ++v) {
        PcmVoice& voice = pcm_[v];
        std::vector<float>& out = pcm_scratch_[v];
        for (std::uint64_t i = 0; i < count; ++i) {
            float sample = 0.0f;
            if (voice.playing) {
                if (voice.silence > 0) {
                    --voice.silence;
                } else {
                    int data = pcm_rom_[voice.base + (voice.position++ & 0xFFFF)];
                    if (data == 0xFF) {
                        voice.playing = false;
                    } else if (data == 0x00) {
                        voice.silence = pcm_rom_[voice.base + (voice.position++ & 0xFFFF)];
                    } else {
                        sample = static_cast<float>(kPcmVolumeTable[voice.volume] * (data - 0x80)) / 32768.0f;
                    }
                }
            }
            out.push_back(sample);
        }
    }
    pcm_samples_done_ = samples;
}

void NamcoSystem86Machine::StartPcm(std::uint32_t voice, std::uint8_t select, std::uint8_t data) {
    if ((select & 0x1F) == 0) return;
    PcmVoice& v = pcm_[voice];
    v.select = select;
    v.playing = true;
    v.base = 0x10000u * ((select & 0xE0) >> 5);
    const std::uint32_t offs = v.base + 2u * ((select & 0x1F) - 1u);
    v.position = (static_cast<std::uint32_t>(pcm_rom_[offs]) << 8) + pcm_rom_[offs + 1];
    v.volume = data >> 6;
    v.silence = 0;
}

void NamcoSystem86Machine::RunMcuTo(std::uint64_t targetCycles) {
    // The MCU's vblank interrupt is held until it takes it.
    while (mcu_cycles_done_ < targetCycles) {
        const std::uint64_t want = targetCycles - mcu_cycles_done_;
        const std::uint64_t chunk = std::min<std::uint64_t>(want, 32);
        const std::uint64_t serviced = mcu_->Snapshot().irq1ServiceCount;
        const std::uint64_t used = mcu_->Execute(chunk);
        mcu_cycles_done_ += used;
        if (mcu_->Snapshot().irq1ServiceCount > serviced) {
            mcu_->SetInputLine(Hd63701InputLine::Irq1, Hd63701InputLineState::Clear);
        }
        if (used == 0) break;
    }
}

void NamcoSystem86Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : cus30_scratch_) buffer.clear();
    for (std::vector<float>& buffer : ym2151_scratch_) buffer.clear();
    for (std::vector<float>& buffer : pcm_scratch_) buffer.clear();

    cumulative_ticks_ += duration.ticks;
    cus30_block_end_samples_ = cumulative_ticks_ * kCus30ClockRate.hz / kNativeRuntimeTickRateHz;
    ym2151_block_end_clocks_ = cumulative_ticks_ * kYm2151ClockRate.hz / kNativeRuntimeTickRateHz;

    const std::uint64_t pulses = cumulative_ticks_ / kVblankPeriodTicks;
    if (pulses > vblank_pulses_) {
        vblank_pulses_ = pulses;
        if (repeated_request_ >= 0) cus30_->Write8(static_cast<std::uint16_t>(kRequestTableOffset + repeated_request_), 0x01);
        mcu_->SetInputLine(Hd63701InputLine::Irq1, Hd63701InputLineState::Assert);
    }

    RunMcuTo(mcu_clock_converter_.TicksToCycles(EmuDuration(cumulative_ticks_)));
    SyncCus30(cus30_block_end_samples_);
    SyncYm2151(ym2151_block_end_clocks_);
    SyncPcm(cumulative_ticks_ * kPcmRateHz / kNativeRuntimeTickRateHz);

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
            sink->WriteSamples(channels_[kYm2151Base + ch].Id, ym2151_scratch_[ch].data(), ym2151_scratch_[ch].size());
        }
        for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
            sink->WriteSamples(channels_[kCus30Base + v].Id, cus30_scratch_[v].data(), cus30_scratch_[v].size());
        }
        for (std::uint32_t v = 0; v < kPcmVoiceCount; ++v) {
            sink->WriteSamples(channels_[kPcmBase + v].Id, pcm_scratch_[v].data(), pcm_scratch_[v].size());
        }
    }
    UpdateChannelRouting();
}

void NamcoSystem86Machine::UpdateChannelRouting() {
    // Only the YM2151's right output is connected on the board; the CUS30 is in its mono mode (the left volume
    // register alone); the sample player is mono. Everything is centred.
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        LogicalChannel& channel = channels_[kYm2151Base + ch];
        channel.RoutingGain = ym2151_->ChannelOutputsRight(ch) ? kYm2151RoutingGain : 0.0f;
        if (!channel.PanOverridden) channel.Pan = 0.0f;
    }
    for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
        LogicalChannel& channel = channels_[kCus30Base + v];
        channel.RoutingGain = kCus30RoutingGain * (static_cast<float>(cus30_->VoiceVolumeLeft(v)) / 15.0f);
        if (!channel.PanOverridden) channel.Pan = 0.0f;
    }
    for (std::uint32_t v = 0; v < kPcmVoiceCount; ++v) {
        LogicalChannel& channel = channels_[kPcmBase + v];
        if (!channel.PanOverridden) channel.Pan = 0.0f;
    }
}

void NamcoSystem86Machine::RunBootWarmup() {
    for (std::uint64_t rendered = 0; rendered < kBootWarmupFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
}

void NamcoSystem86Machine::SendCommand(const MusicCommand& command) {
    // The sound program has no "silence everything" request: the Machine goes back to the state after its start-up
    // run once something has been requested.
    if (command_sent_since_reset_) Reset();
    if ((command.Auxiliary & kControlTrackBit) != 0) return;
    if (command.Kind == MusicCommandKind::Effect) {
        // A sample: the byte the main CPU writes to select it (block in the top three bits, number in the low five). The
        // volume is the one the game's main CPU was seen to write (Rolling Thunder 0, Genpei Toma Den 1).
        StartPcm(0, command.Value, static_cast<std::uint8_t>(board_ == Board::GenpeiTomaDen ? 0x40 : 0x00));
        command_sent_since_reset_ = true;
        return;
    }
    for (std::uint16_t i = 0; i < kRequestTableSize; ++i) {
        cus30_->Write8(static_cast<std::uint16_t>(kRequestTableOffset + i), 0x00);
    }
    if (command.Value >= 0x80) {
        cus30_->Write8(0x380, static_cast<std::uint8_t>(command.Value & 0x7F));
    } else {
        // The game writes a small number (usually 1) into the flag; a track that selects the Nth <driver><set> writes N.
        const std::uint8_t flagValue = (command.Auxiliary & 0x0F) != 0 ? static_cast<std::uint8_t>(command.Auxiliary & 0x0F) : std::uint8_t{0x01};
        cus30_->Write8(static_cast<std::uint16_t>(kRequestTableOffset + command.Value), flagValue);
    }
    repeated_request_ = (command.Auxiliary & kRepeatRequestBit) != 0 ? static_cast<int>(command.Value) : -1;
    command_sent_since_reset_ = true;
}

bool NamcoSystem86Machine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    if (command.Kind == MusicCommandKind::Effect) return true;
    return command.Kind != MusicCommandKind::Wsg;
}

void NamcoSystem86Machine::OnPanOverrideCleared(std::uint32_t) {}
