// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_system2_machine.h"

#include <algorithm>
#include <string>
#include <utility>

namespace {
// 2.048MHz audio CPU cycles per C140 sample (21.333kHz).
constexpr std::uint64_t kCyclesPerC140Sample = 96;
constexpr std::uint64_t kHalfWords = 0x80000;
}  // namespace

NamcoSystem2Machine::NamcoSystem2Machine(std::vector<std::uint8_t> audio_rom, std::vector<std::uint8_t> voice1,
                                         std::vector<std::uint8_t> voice2, Mix mix)
    : audio_rom_(std::move(audio_rom)), mix_(mix), clock_converter_(kNativeRuntimeTickRateHz, kAudioCpuClockRate) {
    audio_rom_.resize(audio_rom_.size() > kAudioRomSize ? kLargeAudioRomSize : kAudioRomSize, 0);
    // The sample ROM's words: the high byte of each word comes from the first voice ROM (words 0 to 0x7FFFF) or the second
    // (words 0x80000 on); a ROM smaller than its half repeats.
    voice_words_.assign(2 * kHalfWords, 0);
    for (std::size_t i = 0; i < kHalfWords && !voice1.empty(); ++i) voice_words_[i] = static_cast<std::uint16_t>(voice1[i % voice1.size()] << 8);
    for (std::size_t i = 0; i < kHalfWords && !voice2.empty(); ++i) voice_words_[kHalfWords + i] = static_cast<std::uint16_t>(voice2[i % voice2.size()] << 8);
}

NamcoSystem2Machine::NamcoSystem2Machine(std::vector<std::uint8_t> audio_rom, std::array<std::vector<std::uint8_t>, 4> voices,
                                         std::array<std::uint32_t, 4> word_offsets, Mix mix)
    : audio_rom_(std::move(audio_rom)), mix_(mix), clock_converter_(kNativeRuntimeTickRateHz, kAudioCpuClockRate), system21_(true) {
    audio_rom_.resize(kAudioRomSize, 0);
    // The image the System 21 board reads: four 512 KB voice ROMs interleaved into 16-bit words, 0x200000 words in all.
    voice_words_.assign(4 * kHalfWords, 0);
    for (std::size_t v = 0; v < voices.size(); ++v) {
        for (std::size_t i = 0; i < voices[v].size() && word_offsets[v] + i < voice_words_.size(); ++i) {
            voice_words_[word_offsets[v] + i] = static_cast<std::uint16_t>(voices[v][i] << 8);
        }
    }
}

NamcoSystem2Machine::~NamcoSystem2Machine() = default;

std::uint64_t NamcoSystem2Machine::AudioNowCycles() const { return cpu_cycles_done_ + cpu_->CyclesConsumedThisCall(); }

void NamcoSystem2Machine::SyncYm2151ToCpu() {
    SyncYm2151(std::min<std::uint64_t>(AudioNowCycles() * kYm2151ClockRate.hz / kAudioCpuClockRate.hz, ym2151_block_end_clocks_));
}

void NamcoSystem2Machine::SyncC140ToCpu() {
    SyncC140(std::min<std::uint64_t>(AudioNowCycles() / kCyclesPerC140Sample, c140_block_end_samples_));
}

void NamcoSystem2Machine::UpdateFirq() {
    cpu_->SetInputLine(M6809InputLine::Firq, c140_->Int1Asserted() ? M6809InputLineState::Assert : M6809InputLineState::Clear);
}

std::uint8_t NamcoSystem2Machine::AudioRead(std::uint16_t address) {
    if (address < 0x4000) {
        const std::size_t base = static_cast<std::size_t>(bank_ % (audio_rom_.size() / 0x4000)) * 0x4000;
        const std::uint8_t value = audio_rom_[base + address];
        if (rom_read_observer_) rom_read_observer_(address, value);
        return value;
    }
    if (address == 0x4000 || address == 0x4001) {
        SyncYm2151ToCpu();
        return ym2151_->ReadStatus();
    }
    if (address >= 0x5000 && address < 0x7000) {
        SyncC140ToCpu();
        return c140_->Read8(static_cast<std::uint16_t>(address & 0x1ff));
    }
    if (address >= 0x7000 && address < 0x8000) {
        const std::uint8_t value = dpram_[address & 0x7ff];
        if (startup_byte_pending_ && (address & 0x7ff) == startup_offset_ && value == startup_first_) {
            dpram_[startup_offset_] = startup_then_;
            startup_byte_pending_ = false;
        }
        return value;
    }
    if (address >= 0x8000 && address < 0xA000) return ram_[address - 0x8000];
    if (address >= 0xC000) {
        const std::uint8_t value = audio_rom_[address - 0xC000];
        if (rom_read_observer_) rom_read_observer_(address, value);
        return value;
    }
    return 0x00;
}

void NamcoSystem2Machine::AudioWrite(std::uint16_t address, std::uint8_t value) {
    if (address == 0x4000 || address == 0x4001) {
        SyncYm2151ToCpu();
        if (address == 0x4000) ym2151_->WriteAddress(value);
        else {
            ym2151_->WriteData(value);
            for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) ApplyYm2151Routing(ch, true);
        }
        if (write_observer_) write_observer_(true, static_cast<std::uint16_t>(address - 0x4000), value, AudioNowCycles());
    } else if (address >= 0x5000 && address < 0x7000) {
        SyncC140ToCpu();
        const std::uint16_t offset = static_cast<std::uint16_t>(address & 0x1ff);
        c140_->Write8(offset, value);
        if (offset < 0x180 && (offset & 0xf) <= 1) ApplyC140Routing(offset >> 4, true);
        if (write_observer_) write_observer_(false, offset, value, AudioNowCycles());
        UpdateFirq();
    } else if (address >= 0x7000 && address < 0x8000) {
        dpram_[address & 0x7ff] = value;
    } else if (address >= 0x8000 && address < 0xA000) {
        ram_[address - 0x8000] = value;
    } else if (address == 0xC000 || address == 0xC001) {
        bank_ = value >> 4;
    }
}

void NamcoSystem2Machine::Initialize() {
    auto cpu = std::make_unique<MameDerivedM6809Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    auto c140 = std::make_unique<C140DeviceAdapter>(C140DeviceAdapter::Type::C140, kC140ClockHz);
    c140_ = c140.get();
    c140_->SetRom(voice_words_);
    if (system21_) c140_->SetRomLayout(C140DeviceAdapter::RomLayout::Namcos21);
    device_manager_.Add(std::move(c140));
    auto ym2151 = std::make_unique<Ym2151DeviceAdapter>([](bool) {});
    ym2151_ = ym2151.get();
    device_manager_.Add(std::move(ym2151));

    cpu_->SetMemoryCallbacks([this](std::uint16_t addr) { return AudioRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { AudioWrite(addr, value); });

    channels_.clear();
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
        LogicalChannel channel;
        channel.Id = kYm2151Base + ch;
        channel.DeviceName = "YM2151";
        channel.ChannelName = "FM" + std::to_string(ch + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kYm2151ClockRate.hz / Ym2151DeviceAdapter::kInputClocksPerSample);
        channel.RoutingGain = mix_.ym2151;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t v = 0; v < C140DeviceAdapter::kMaxVoices; ++v) {
        LogicalChannel channel;
        channel.Id = kC140Base + v;
        channel.DeviceName = "C140";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = kC140ClockHz;
        channel.RoutingGain = 0.0f;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    c140_scratch_.assign(C140DeviceAdapter::kMaxVoices, {});
    ym2151_scratch_.assign(Ym2151DeviceAdapter::kChannelCount, {});

    ResetState();
    RunBootWarmup();
}

void NamcoSystem2Machine::ResetState() {
    dpram_.fill(std::uint8_t{0});
    // The start-up handshake the main CPU leaves: the sound program waits for this byte before it begins.
    dpram_[kHandshakeOffset] = kHandshakeValue;
    for (const auto& [offset, value] : dpram_preset_) dpram_[offset & 0x7ff] = value;
    startup_byte_pending_ = has_startup_byte_;
    ram_.fill(std::uint8_t{0});
    bank_ = 0;
    c140_->Reset();
    ym2151_->Reset();
    ym2151_routing_.fill(RoutingShadow{});
    c140_routing_.fill(RoutingShadow{});
    cpu_->Reset();
    cumulative_ticks_ = 0;
    cpu_cycles_done_ = 0;
    ym2151_clocks_done_ = 0;
    ym2151_block_end_clocks_ = 0;
    c140_samples_done_ = 0;
    c140_block_end_samples_ = 0;
    irq_pulses_ = 0;
    command_sent_since_reset_ = false;
    frame_writes_active_ = false;
    frame_write_count_ = 0;
    UpdateFirq();
}

void NamcoSystem2Machine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoSystem2Machine::Shutdown() {}

std::vector<LogicalChannel>& NamcoSystem2Machine::LogicalChannels() { return channels_; }

void NamcoSystem2Machine::SyncYm2151(std::uint64_t clocks) {
    if (clocks <= ym2151_clocks_done_) return;
    ym2151_->Render(clocks - ym2151_clocks_done_, ym2151_scratch_);
    ym2151_clocks_done_ = clocks;
}

void NamcoSystem2Machine::SyncC140(std::uint64_t samples) {
    if (samples <= c140_samples_done_) return;
    const std::uint64_t count = samples - c140_samples_done_;
    c140_->AdvanceTimer(count);
    c140_->Render(count, c140_scratch_);
    c140_samples_done_ = samples;
}

static constexpr std::uint8_t kRaceParameters[5] = {0x38, 0x2E, 0x08, 0x0B, 0xCA};

void NamcoSystem2Machine::RunSlice(std::uint64_t sliceEndTicks) {
    // The 60 Hz writes the game makes while its race music runs: a running flag every frame and, from the 120th frame on
    // (2 seconds after the request), the music number and the parameter bytes after it.
    while (frame_writes_active_ && frame_write_next_tick_ <= sliceEndTicks) {
        dpram_[kFrameFlagOffset] = kFrameFlagValue;
        if (frame_write_count_ >= kFrameParameterDelay) {
            dpram_[kFrameParameterOffset] = kFrameParameterValue;
            dpram_[kRaceMusicOffset] = frame_write_count_ < kFrameParameterDelay + kRaceStartFrames ? race_music_ : std::uint8_t{0x80};
            for (std::uint16_t i = 0; i < 5; ++i) dpram_[kRaceMusicOffset + 1 + i] = kRaceParameters[i];
        }
        ++frame_write_count_;
        frame_write_next_tick_ += kFramePeriodTicks;
    }
    const std::uint64_t pulses = sliceEndTicks / kIrqPeriodTicks;
    if (pulses > irq_pulses_) {
        irq_pulses_ = pulses;
        cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Assert);
    }
    const std::uint64_t target = clock_converter_.TicksToCycles(EmuDuration(sliceEndTicks));
    while (cpu_cycles_done_ < target) {
        const std::uint64_t serviced = cpu_->Snapshot().irqServiceCount;
        const std::uint64_t used = cpu_->Execute(target - cpu_cycles_done_);
        cpu_cycles_done_ += used;
        // The 120Hz interrupt is a hold line: the CPU taking it releases it.
        if (cpu_->Snapshot().irqServiceCount > serviced) cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Clear);
        if (used == 0) break;
    }
    // The C140's INT1 timer runs on its own clock: bring it up to the CPU's time between bus accesses.
    SyncC140(std::min<std::uint64_t>(cpu_cycles_done_ / kCyclesPerC140Sample, c140_block_end_samples_));
    UpdateFirq();
}

void NamcoSystem2Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    render_sink_ = sink;
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : c140_scratch_) buffer.clear();
    for (std::vector<float>& buffer : ym2151_scratch_) buffer.clear();

    const std::uint64_t blockEnd = cumulative_ticks_ + duration.ticks;
    c140_block_end_samples_ = blockEnd * kAudioCpuClockRate.hz / kNativeRuntimeTickRateHz / kCyclesPerC140Sample;
    ym2151_block_end_clocks_ = blockEnd * kYm2151ClockRate.hz / kNativeRuntimeTickRateHz;
    while (cumulative_ticks_ < blockEnd) {
        cumulative_ticks_ = std::min<std::uint64_t>(cumulative_ticks_ + kSliceTicks, blockEnd);
        RunSlice(cumulative_ticks_);
    }
    SyncC140(c140_block_end_samples_);
    SyncYm2151(ym2151_block_end_clocks_);

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) {
            sink->WriteSamples(channels_[kYm2151Base + ch].Id, ym2151_scratch_[ch].data(), ym2151_scratch_[ch].size());
        }
        for (std::uint32_t v = 0; v < C140DeviceAdapter::kMaxVoices; ++v) {
            sink->WriteSamples(channels_[kC140Base + v].Id, c140_scratch_[v].data(), c140_scratch_[v].size());
        }
    }
    render_sink_ = nullptr;
    UpdateChannelRouting();
}

void NamcoSystem2Machine::ApplyYm2151Routing(std::uint32_t ch, bool mark) {
    const bool left = ym2151_->ChannelOutputsLeft(ch);
    const bool right = ym2151_->ChannelOutputsRight(ch);
    const float gain = mix_.ym2151 * static_cast<float>((left ? 1 : 0) + (right ? 1 : 0));
    const float pan = (left == right) ? 0.0f : (left ? -1.0f : 1.0f);
    RoutingShadow& shadow = ym2151_routing_[ch];
    LogicalChannel& channel = channels_[kYm2151Base + ch];
    const bool changed = gain != shadow.gain || pan != shadow.pan;
    shadow = {gain, pan};
    channel.RoutingGain = gain;
    if (!channel.PanOverridden) channel.Pan = pan;
    if (changed && mark && render_sink_ != nullptr) render_sink_->AddRoutingEvent(channel.Id, ym2151_scratch_[ch].size(), gain, pan);
}

void NamcoSystem2Machine::ApplyC140Routing(std::uint32_t voice, bool mark) {
    const float left = static_cast<float>(c140_->VoiceVolumeLeft(voice));
    const float right = static_cast<float>(c140_->VoiceVolumeRight(voice));
    const float sum = left + right;
    const float gain = mix_.c140 * sum;
    const float pan = sum > 0.0f ? (right - left) / sum : 0.0f;
    RoutingShadow& shadow = c140_routing_[voice];
    LogicalChannel& channel = channels_[kC140Base + voice];
    const bool changed = gain != shadow.gain || pan != shadow.pan;
    shadow = {gain, pan};
    channel.RoutingGain = gain;
    if (!channel.PanOverridden) channel.Pan = pan;
    if (changed && mark && render_sink_ != nullptr) render_sink_->AddRoutingEvent(channel.Id, c140_scratch_[voice].size(), gain, pan);
}

void NamcoSystem2Machine::UpdateChannelRouting() {
    for (std::uint32_t ch = 0; ch < Ym2151DeviceAdapter::kChannelCount; ++ch) ApplyYm2151Routing(ch, false);
    for (std::uint32_t v = 0; v < C140DeviceAdapter::kMaxVoices; ++v) ApplyC140Routing(v, false);
}

void NamcoSystem2Machine::RunBootWarmup() {
    for (std::uint64_t rendered = 0; rendered < kBootWarmupFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
}

void NamcoSystem2Machine::SendCommand(const MusicCommand& command) {
    // The sound program has no "silence everything" request: the Machine goes back to the state after its start-up run
    // once something has been requested.
    if (command_sent_since_reset_) Reset();
    if ((command.Auxiliary & kControlTrackBit) != 0) return;
    std::uint16_t slot = command.Kind == MusicCommandKind::Effect ? effect_slot_ : song_slot_;
    if (third_slot_enabled_ && command.Kind == MusicCommandKind::Effect && command.Value >= kThirdSlotFirst && command.Value < kThirdSlotLimit) {
        slot = kThirdSlot;
        frame_writes_active_ = true;
        frame_write_count_ = 0;
        frame_write_next_tick_ = cumulative_ticks_;
    }
    if (command.High != 0) dpram_[kBankOffsetByte] = arrange_bank_;
    dpram_[slot] = command.Value;
    dpram_[slot + 1] = kRequestFlag;
    command_sent_since_reset_ = true;
}

bool NamcoSystem2Machine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    return command.Kind != MusicCommandKind::Wsg && command.High <= 1;
}

void NamcoSystem2Machine::OnPanOverrideCleared(std::uint32_t) {}
