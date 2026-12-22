// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_tceptor_machine.h"

#include <algorithm>
#include <string>
#include <utility>

namespace {
constexpr std::uint16_t kCus30Start = 0x1000;
constexpr std::uint16_t kCus30End = 0x13FF;
constexpr std::uint16_t kInternalRomStart = 0xF000;
// The HD63701 executes 64 cycles in one CUS30 sample (1.536MHz / 24kHz).
constexpr std::uint64_t kMcuCyclesPerCus30Sample = 64;
constexpr double kDacTicksPerCycle = static_cast<double>(kNativeRuntimeTickRateHz) / 2'048'000.0;
}  // namespace

NamcoTceptorMachine::NamcoTceptorMachine(std::vector<std::uint8_t> internal_rom, std::vector<std::uint8_t> sub_rom,
                                         std::vector<std::uint8_t> audio1_rom, std::vector<std::uint8_t> audio2_rom)
    : internal_rom_(std::move(internal_rom)),
      sub_rom_(std::move(sub_rom)),
      audio1_rom_(std::move(audio1_rom)),
      audio2_rom_(std::move(audio2_rom)),
      mcu_clock_converter_(kNativeRuntimeTickRateHz, kMcuClockRate),
      audio_clock_converter_(kNativeRuntimeTickRateHz, kAudioCpuClockRate) {
    internal_rom_.resize(kInternalRomSize, 0);
    sub_rom_.resize(kSubRomSize, 0);
    audio1_rom_.resize(kAudioRomSize, 0);
    audio2_rom_.resize(kAudioRomSize, 0);
}

NamcoTceptorMachine::~NamcoTceptorMachine() = default;

std::uint64_t NamcoTceptorMachine::McuNowCycles() const { return mcu_cycles_done_ + mcu_->CyclesConsumedThisCall(); }
std::uint64_t NamcoTceptorMachine::AudioANowCycles() const { return audio_a_cycles_done_ + audio_a_->CyclesConsumedThisCall(); }
std::uint64_t NamcoTceptorMachine::AudioBNowCycles() const { return audio_b_cycles_done_ + audio_b_->CyclesConsumedThisCall(); }

void NamcoTceptorMachine::SyncCus30ToMcu() {
    SyncCus30(std::min<std::uint64_t>(McuNowCycles() / kMcuCyclesPerCus30Sample, cus30_block_end_samples_));
}

void NamcoTceptorMachine::SyncYm2151ToAudioA() {
    SyncYm2151(std::min<std::uint64_t>(AudioANowCycles() * kYm2151ClockRate.hz / kAudioCpuClockRate.hz, ym2151_block_end_clocks_));
}

std::uint8_t NamcoTceptorMachine::McuRead(std::uint16_t address) {
    if (address >= kCus30Start && address <= kCus30End) {
        // Only the waveform RAM and the registers (below 0x140) affect the sound.
        if (address < kCus30Start + 0x140) SyncCus30ToMcu();
        return cus30_->Read8(static_cast<std::uint16_t>(address - kCus30Start));
    }
    if (address >= 0x1400 && address <= 0x17FF) return mcu_ram_[address - 0x1400];
    if (address >= 0x2000 && address <= 0x20FF) return mcu_shared_[address - 0x2000];
    // The DIP switch rows and the input ports: factory settings, nothing pressed.
    if (address >= 0x2100 && address <= 0x2101) return 0xFF;
    if (address >= 0x2200 && address <= 0x2201) return 0xFF;
    if (address >= 0x8000 && address <= 0xBFFF) return sub_rom_[address - 0x8000];
    if (address >= 0xC000 && address <= 0xC7FF) return mcu_ram2_[address - 0xC000];
    if (address >= 0xC800 && address <= 0xDFFF) return nvram_[address - 0xC800];
    if (address >= kInternalRomStart) return internal_rom_[address - kInternalRomStart];
    return 0x00;  // unmapped
}

void NamcoTceptorMachine::McuWrite(std::uint16_t address, std::uint8_t value) {
    if (address >= kCus30Start && address <= kCus30End) {
        if (address < kCus30Start + 0x140) SyncCus30ToMcu();
        cus30_->Write8(static_cast<std::uint16_t>(address - kCus30Start), value);
        if (write_observer_) write_observer_(false, static_cast<std::uint16_t>(address - kCus30Start), value, McuNowCycles());
        return;
    }
    if (address >= 0x1400 && address <= 0x17FF) {
        mcu_ram_[address - 0x1400] = value;
        return;
    }
    if (address >= 0x2000 && address <= 0x20FF) {
        mcu_shared_[address - 0x2000] = value;
        if (shared_write_observer_) shared_write_observer_(static_cast<std::uint16_t>(address - 0x2000), value, McuNowCycles());
        return;
    }
    if (address == 0x8000) {
        mcu_irq_enabled_ = false;
        return;
    }
    if (address == 0x8800) {
        mcu_irq_enabled_ = true;
        return;
    }
    if (address >= 0xC000 && address <= 0xC7FF) {
        mcu_ram2_[address - 0xC000] = value;
        return;
    }
    if (address >= 0xC800 && address <= 0xDFFF) nvram_[address - 0xC800] = value;
}

std::uint8_t NamcoTceptorMachine::AudioARead(std::uint16_t address) {
    if (address < 0x100) return sound_shared_[address];
    if (address < 0x200) return a_ram1_[address - 0x100];
    if (address < 0x300) return a_ram2_[address - 0x200];
    if (address >= 0x300 && address <= 0x30F) return a_ram3_[address - 0x300];
    if (address == 0x2000 || address == 0x2001) {
        SyncYm2151ToAudioA();
        return ym2151_->ReadStatus();
    }
    if (address >= 0x3000 && address <= 0x30FF) return mcu_shared_[address - 0x3000];
    if (address >= 0x8000) return audio1_rom_[address - 0x8000];
    return 0x00;
}

void NamcoTceptorMachine::AudioAWrite(std::uint16_t address, std::uint8_t value) {
    if (address < 0x100) {
        sound_shared_[address] = value;
        if (audio_a_shared_observer_) audio_a_shared_observer_(address, value, AudioANowCycles());
    } else if (address < 0x200) {
        a_ram1_[address - 0x100] = value;
    } else if (address < 0x300) {
        a_ram2_[address - 0x200] = value;
    } else if (address >= 0x300 && address <= 0x30F) {
        a_ram3_[address - 0x300] = value;
    } else if (address == 0x2000 || address == 0x2001) {
        SyncYm2151ToAudioA();
        if (address == 0x2000) ym2151_->WriteAddress(value); else ym2151_->WriteData(value);
        if (write_observer_) write_observer_(true, static_cast<std::uint16_t>(address - 0x2000), value, AudioANowCycles());
    } else if (address >= 0x3000 && address <= 0x30FF) {
        mcu_shared_[address - 0x3000] = value;
    }
}

std::uint8_t NamcoTceptorMachine::AudioBRead(std::uint16_t address) {
    if (address < 0x100) return sound_shared_[address];
    if (address < 0x200) return b_ram_[address - 0x100];
    if (address >= 0x8000) return audio2_rom_[address - 0x8000];
    return 0x00;
}

void NamcoTceptorMachine::AudioBWrite(std::uint16_t address, std::uint8_t value) {
    if (address < 0x100) {
        sound_shared_[address] = value;
    } else if (address < 0x200) {
        b_ram_[address - 0x100] = value;
    } else if (address == 0x4000) {
        dac_.RecordWrite(AudioBNowCycles() - audio_b_cycles_at_block_start_, value);
        if (dac_observer_) dac_observer_(value, AudioBNowCycles());
    }
}

void NamcoTceptorMachine::Initialize() {
    auto mcu = std::make_unique<MameDerivedHd63701Adapter>();
    mcu_ = mcu.get();
    device_manager_.Add(std::move(mcu));
    auto audio_a = std::make_unique<MameDerivedR65c02Adapter>();
    audio_a_ = audio_a.get();
    device_manager_.Add(std::move(audio_a));
    auto audio_b = std::make_unique<MameDerivedR65c02Adapter>();
    audio_b_ = audio_b.get();
    device_manager_.Add(std::move(audio_b));
    auto cus30 = std::make_unique<Cus30DeviceAdapter>();
    cus30_ = cus30.get();
    cus30_->Configure(static_cast<std::uint32_t>(kCus30ClockRate.hz), false);
    device_manager_.Add(std::move(cus30));
    auto ym2151 = std::make_unique<Ym2151DeviceAdapter>([](bool) {});
    ym2151_ = ym2151.get();
    device_manager_.Add(std::move(ym2151));

    mcu_->SetPort1Callbacks([]() -> std::uint8_t { return 0xFF; }, nullptr);
    mcu_->SetPort2Callbacks([]() -> std::uint8_t { return 0xFF; }, nullptr);
    mcu_->SetMemoryCallbacks([this](std::uint16_t addr) { return McuRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { McuWrite(addr, value); });
    audio_a_->SetMemoryCallbacks([this](std::uint16_t addr) { return AudioARead(addr); },
                                 [this](std::uint16_t addr, std::uint8_t value) { AudioAWrite(addr, value); });
    audio_b_->SetMemoryCallbacks([this](std::uint16_t addr) { return AudioBRead(addr); },
                                 [this](std::uint16_t addr, std::uint8_t value) { AudioBWrite(addr, value); });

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
    {
        LogicalChannel channel;
        channel.Id = kDacBase;
        channel.DeviceName = "DAC (R-2R)";
        channel.ChannelName = "Output";
        channel.NativeSampleRate = static_cast<std::uint32_t>(kNativeRuntimeTickRateHz);
        channel.RoutingGain = kDacRoutingGain;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    cus30_scratch_.assign(Cus30DeviceAdapter::kVoiceCount, {});
    ym2151_scratch_.assign(Ym2151DeviceAdapter::kChannelCount, {});

    ResetState();
    RunBootWarmup();
}

void NamcoTceptorMachine::ResetState() {
    mcu_ram_.fill(std::uint8_t{0});
    mcu_ram2_.fill(std::uint8_t{0});
    nvram_.fill(std::uint8_t{0xFF});
    mcu_shared_.fill(std::uint8_t{0});
    sound_shared_.fill(std::uint8_t{0});
    a_ram1_.fill(std::uint8_t{0});
    a_ram2_.fill(std::uint8_t{0});
    a_ram3_.fill(std::uint8_t{0});
    b_ram_.fill(std::uint8_t{0});
    cus30_->Reset();
    ym2151_->Reset();
    dac_.Reset();
    dac_dc_x_ = 0.0f;
    dac_dc_y_ = 0.0f;
    dac_dc_primed_ = false;
    mcu_->ClearInternalRam();
    mcu_->ClearPowerOnState();
    mcu_->Reset();
    audio_a_->Reset();
    audio_b_->Reset();
    cumulative_ticks_ = 0;
    mcu_cycles_done_ = 0;
    audio_a_cycles_done_ = 0;
    audio_b_cycles_done_ = 0;
    audio_b_cycles_at_block_start_ = 0;
    cus30_samples_done_ = 0;
    cus30_block_end_samples_ = 0;
    ym2151_clocks_done_ = 0;
    ym2151_block_end_clocks_ = 0;
    vblank_pulses_ = 0;
    mcu_irq_enabled_ = false;
    command_sent_since_reset_ = false;
    command_frames_left_ = 0;
    strobe_pending_ = 0;
    strobe_clear_ = 0;
    repeated_request_ = -1;
}

void NamcoTceptorMachine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoTceptorMachine::Shutdown() {}

std::vector<LogicalChannel>& NamcoTceptorMachine::LogicalChannels() { return channels_; }

void NamcoTceptorMachine::SyncCus30(std::uint64_t samples) {
    if (samples <= cus30_samples_done_) return;
    cus30_->Render(samples - cus30_samples_done_, cus30_scratch_);
    cus30_samples_done_ = samples;
}

void NamcoTceptorMachine::SyncYm2151(std::uint64_t clocks) {
    if (clocks <= ym2151_clocks_done_) return;
    ym2151_->Render(clocks - ym2151_clocks_done_, ym2151_scratch_);
    ym2151_clocks_done_ = clocks;
}

// The writes the game's main CPU makes into the CUS30's shared RAM right after power-on, by frame number (as seen in the
// original): the second request port gets its value 2 and a strobe, the sound-test port 0x380 area is initialised.
void NamcoTceptorMachine::BootRequests(std::uint64_t frame) {
    switch (frame) {
    case 18:
        cus30_->Write8(kSecondFlagOffset, 0);
        cus30_->Write8(kCommandValueOffset, 0);
        cus30_->Write8(kSecondValueOffset, 2);
        cus30_->Write8(0x382, 0);
        cus30_->Write8(0x383, 1);
        cus30_->Write8(0x380, 3);
        break;
    case 20:
        cus30_->Write8(kCommandFlagOffset, 1);
        cus30_->Write8(kSecondFlagOffset, 1);
        break;
    case 21:
        cus30_->Write8(kCommandFlagOffset, 1);
        cus30_->Write8(kSecondFlagOffset, 0);
        break;
    case 22:
    case 23:
        cus30_->Write8(kCommandFlagOffset, 0);
        break;
    default:
        break;
    }
}

void NamcoTceptorMachine::TickCommand() {
    BootRequests(vblank_pulses_);
    for (const ScheduledWrite& w : scheduled_) {
        if (w.frame == vblank_pulses_) cus30_->Write8(w.offset, w.value);
    }
    // The game writes the value, sets the strobe byte to 1 in the next frame and back to 0 two frames later.
    if (strobe_pending_ != 0) {
        cus30_->Write8(static_cast<std::uint16_t>(strobe_pending_), 1);
        strobe_clear_ = strobe_pending_;
        strobe_pending_ = 0;
        command_frames_left_ = 2;
    } else if (command_frames_left_ > 0 && --command_frames_left_ == 0) {
        cus30_->Write8(static_cast<std::uint16_t>(strobe_clear_), 0);
    }
    if (repeated_request_ >= 0) cus30_->Write8(static_cast<std::uint16_t>(kSfxTableOffset + repeated_request_), 0x01);
}

void NamcoTceptorMachine::RunSlice(std::uint64_t sliceEndTicks) {
    cus30_block_end_samples_ = std::max<std::uint64_t>(cus30_block_end_samples_, 0);
    const std::uint64_t pulses = sliceEndTicks / kVblankPeriodTicks;
    if (pulses > vblank_pulses_) {
        vblank_pulses_ = pulses;
        TickCommand();
        if (mcu_irq_enabled_) {
            mcu_->SetInputLine(Hd63701InputLine::Irq1, Hd63701InputLineState::Assert);
        } else {
            mcu_irq_enabled_ = true;
        }
    }
    const EmuDuration end(sliceEndTicks);
    const std::uint64_t mcuTarget = mcu_clock_converter_.TicksToCycles(end);
    while (mcu_cycles_done_ < mcuTarget) {
        const std::uint64_t serviced = mcu_->Snapshot().irq1ServiceCount;
        const std::uint64_t used = mcu_->Execute(mcuTarget - mcu_cycles_done_);
        mcu_cycles_done_ += used;
        if (mcu_->Snapshot().irq1ServiceCount > serviced) {
            mcu_->SetInputLine(Hd63701InputLine::Irq1, Hd63701InputLineState::Clear);
        }
        if (used == 0) break;
    }
    const std::uint64_t audioTarget = audio_clock_converter_.TicksToCycles(end);
    if (audioTarget > audio_a_cycles_done_) audio_a_cycles_done_ += audio_a_->Execute(audioTarget - audio_a_cycles_done_);
    if (audioTarget > audio_b_cycles_done_) audio_b_cycles_done_ += audio_b_->Execute(audioTarget - audio_b_cycles_done_);
}

void NamcoTceptorMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : cus30_scratch_) buffer.clear();
    for (std::vector<float>& buffer : ym2151_scratch_) buffer.clear();
    dac_.BeginBlock();
    audio_b_cycles_at_block_start_ = audio_b_cycles_done_;

    const std::uint64_t blockEnd = cumulative_ticks_ + duration.ticks;
    cus30_block_end_samples_ = blockEnd * kCus30ClockRate.hz / kNativeRuntimeTickRateHz;
    ym2151_block_end_clocks_ = blockEnd * kYm2151ClockRate.hz / kNativeRuntimeTickRateHz;
    while (cumulative_ticks_ < blockEnd) {
        cumulative_ticks_ = std::min<std::uint64_t>(cumulative_ticks_ + kSliceTicks, blockEnd);
        RunSlice(cumulative_ticks_);
    }
    SyncCus30(cus30_block_end_samples_);
    SyncYm2151(ym2151_block_end_clocks_);
    dac_.Reconstruct(dac_scratch_, static_cast<std::size_t>(duration.ticks), kDacTicksPerCycle);
    {
        // High-pass at about 5 Hz at the 192 kHz output rate.
        constexpr float kPole = 0.999836f;
        for (float& sample : dac_scratch_) {
            if (!dac_dc_primed_) { dac_dc_x_ = sample; dac_dc_y_ = 0.0f; dac_dc_primed_ = true; }
            const float x = sample;
            dac_dc_y_ = x - dac_dc_x_ + kPole * dac_dc_y_;
            dac_dc_x_ = x;
            sample = dac_dc_y_;
        }
    }

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
            sink->WriteSamples(channels_[kYm2151Base + ch].Id, ym2151_scratch_[ch].data(), ym2151_scratch_[ch].size());
        }
        for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
            sink->WriteSamples(channels_[kCus30Base + v].Id, cus30_scratch_[v].data(), cus30_scratch_[v].size());
        }
        sink->WriteSamples(channels_[kDacBase].Id, dac_scratch_.data(), dac_scratch_.size());
    }
    UpdateChannelRouting();
}

void NamcoTceptorMachine::UpdateChannelRouting() {
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        const bool left = ym2151_->ChannelOutputsLeft(ch);
        const bool right = ym2151_->ChannelOutputsRight(ch);
        LogicalChannel& channel = channels_[kYm2151Base + ch];
        channel.RoutingGain = kYm2151RoutingGain * static_cast<float>((left ? 1 : 0) + (right ? 1 : 0)) * 0.5f;
        if (!channel.PanOverridden) channel.Pan = (left == right) ? 0.0f : (left ? -1.0f : 1.0f);
    }
    for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
        const int left = cus30_->VoiceVolumeLeft(v);
        const int right = cus30_->VoiceVolumeRight(v);
        LogicalChannel& channel = channels_[kCus30Base + v];
        const mame_route::Routed routed = mame_route::FromStereoRoutes(kCus30Route, kCus30Route, mame_route::kNamco8VoiceScale,
                                                                       static_cast<float>(left) / 15.0f, static_cast<float>(right) / 15.0f);
        channel.RoutingGain = routed.gain;
        if (!channel.PanOverridden) channel.Pan = routed.pan;
    }
    if (!channels_[kDacBase].PanOverridden) channels_[kDacBase].Pan = 0.0f;
}

void NamcoTceptorMachine::RunBootWarmup() {
    for (std::uint64_t rendered = 0; rendered < kBootWarmupFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
}

void NamcoTceptorMachine::SendCommand(const MusicCommand& command) {
    // The sound program has no "silence everything" request: the Machine goes back to the state after its start-up run
    // once something has been requested.
    if (command_sent_since_reset_ && !keep_state_for_test_) Reset();
    if ((command.Auxiliary & kControlTrackBit) != 0) return;
    if (command.Kind == MusicCommandKind::Effect) {
        for (std::uint16_t i = 0; i < kSfxTableSize; ++i) cus30_->Write8(static_cast<std::uint16_t>(kSfxTableOffset + i), 0x00);
        if (command.Value < kSfxTableSize) cus30_->Write8(static_cast<std::uint16_t>(kSfxTableOffset + command.Value), 0x01);
        repeated_request_ = (command.Auxiliary & kRepeatRequestBit) != 0 ? static_cast<int>(command.Value) : -1;
    } else if ((command.Auxiliary & 3) == 1) {
        cus30_->Write8(kSecondValueOffset, command.Value);
        strobe_pending_ = kSecondFlagOffset;
    } else {
        // A song without a header of its own (the game never requests those) plays with the three bytes (tempo, a song flag and a
        // volume) that the previous song left in the sound program's shared RAM; on a fresh board they are 0 and the song
        // runs at the wrong speed. The game plays those songs after its gameplay song, so that song's values are used.
        if (!keep_state_for_test_) {
            for (const auto& seed : kSongVolumeSeeds) sound_shared_[seed.address] = seed.value;
        }
        cus30_->Write8(kCommandValueOffset, command.Value);
        strobe_pending_ = kCommandFlagOffset;
    }
    command_sent_since_reset_ = true;
}

bool NamcoTceptorMachine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    return command.Kind != MusicCommandKind::Wsg;
}

void NamcoTceptorMachine::OnPanOverrideCleared(std::uint32_t) {}
