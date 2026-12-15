// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_cus60_machine.h"

#include <algorithm>
#include <string>
#include <utility>

namespace {
constexpr std::uint16_t kCus30Start = 0x1000;
constexpr std::uint16_t kCus30End = 0x13FF;
constexpr std::uint16_t kIrqControlStart = 0x4000;
constexpr std::uint16_t kIrqControlEnd = 0x7FFF;
constexpr std::uint16_t kSubRomStart = 0x8000;
constexpr std::uint16_t kRamStart = 0xC000;
constexpr std::uint16_t kInternalRomStart = 0xF000;
constexpr std::uint16_t kPacLandInputStart = 0xD000;
constexpr std::uint16_t kPacLandInputEnd = 0xD003;
// The MCU executes 64 cycles in one CUS30 sample (1.536MHz / 24kHz).
constexpr std::uint64_t kMcuCyclesPerCus30Sample = 64;
}  // namespace

NamcoCus60Machine::NamcoCus60Machine(Board board, std::vector<std::uint8_t> internal_rom, std::vector<std::uint8_t> sub_rom)
    : board_(board),
      internal_rom_(std::move(internal_rom)),
      sub_rom_(std::move(sub_rom)),
      mcu_clock_converter_(kNativeRuntimeTickRateHz, kMcuClockRate) {
    internal_rom_.resize(kInternalRomSize, 0);
    sub_rom_.resize(kSubRomSize, 0);
}

NamcoCus60Machine::~NamcoCus60Machine() = default;

std::uint8_t NamcoCus60Machine::McuRead(std::uint16_t address) {
    if (address >= kCus30Start && address <= kCus30End) {
        SyncCus30(std::min<std::uint64_t>(
            (mcu_cycles_done_ + mcu_->CyclesConsumedThisCall()) / kMcuCyclesPerCus30Sample, cus30_block_end_samples_));
        const std::uint8_t value = cus30_->Read8(static_cast<std::uint16_t>(address - kCus30Start));
        if (cus30_access_observer_) cus30_access_observer_(false, static_cast<std::uint16_t>(address - kCus30Start), value);
        return value;
    }
    if (address >= kSubRomStart && address < kSubRomStart + kSubRomSize) return sub_rom_[address - kSubRomStart];
    if (address >= kRamStart && address < kRamStart + ram_.size()) {
        if (ram_access_observer_) ram_access_observer_(false, address, ram_[address - kRamStart]);
        return ram_[address - kRamStart];
    }
    if (address >= kInternalRomStart) return internal_rom_[address - kInternalRomStart];
    // Pac-Land's four input bytes (DIP switches and the two memory mapped ports): nothing pressed, factory DIP settings.
    if (board_ == Board::PacLand && address >= kPacLandInputStart && address <= kPacLandInputEnd) return pacland_input_[address - kPacLandInputStart];
    return 0x00;  // unmapped
}

void NamcoCus60Machine::McuWrite(std::uint16_t address, std::uint8_t value) {
    (void)value;
    if (address >= kCus30Start && address <= kCus30End) {
        SyncCus30(std::min<std::uint64_t>(
            (mcu_cycles_done_ + mcu_->CyclesConsumedThisCall()) / kMcuCyclesPerCus30Sample, cus30_block_end_samples_));
        cus30_->Write8(static_cast<std::uint16_t>(address - kCus30Start), value);
        if (cus30_access_observer_) cus30_access_observer_(true, static_cast<std::uint16_t>(address - kCus30Start), value);
        return;
    }
    if (address >= kRamStart && address < kRamStart + ram_.size()) {
        ram_[address - kRamStart] = value;
        if (ram_access_observer_) ram_access_observer_(true, address, value);
        return;
    }
    if (board_ != Board::Baraduke && address >= kIrqControlStart && address <= kIrqControlEnd) {
        irq_enabled_ = (address & 0x2000) == 0;
        if (!irq_enabled_) mcu_->SetInputLine(Hd63701InputLine::Irq1, Hd63701InputLineState::Clear);
    }
}

void NamcoCus60Machine::Initialize() {
    auto mcu = std::make_unique<MameDerivedHd63701Adapter>();
    mcu_ = mcu.get();
    device_manager_.Add(std::move(mcu));
    auto cus30 = std::make_unique<Cus30DeviceAdapter>();
    cus30_ = cus30.get();
    cus30_->Configure(static_cast<std::uint32_t>(kCus30ClockRate.hz), true);
    device_manager_.Add(std::move(cus30));

    // No input is pressed: the active-low input ports read all ones.
    // The MCU selects an input row through port 1 and reads it back; the rows of the DIP switches read as the defaults
    // (five bits), the rows of the players' controls as released.
    mcu_->SetPort1Callbacks([this]() -> std::uint8_t { return board_ != Board::PacLand && input_port_select_ <= 3 ? 0x1F : 0xFF; },
                            [this](std::uint8_t data) { if ((data & 0xE0) == 0x60) input_port_select_ = data & 0x07; });
    mcu_->SetPort2Callbacks([]() -> std::uint8_t { return 0xFF; }, nullptr);
    mcu_->SetMemoryCallbacks([this](std::uint16_t addr) { return McuRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { McuWrite(addr, value); });

    channels_.clear();
    for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
        LogicalChannel channel;
        channel.Id = v;
        channel.DeviceName = "CUS30";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kCus30ClockRate.hz / Cus30DeviceAdapter::kInputClocksPerSample) * cus30_->OutputSamplesPerClock();
        channel.RoutingGain = kCus30RoutingGain;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    cus30_scratch_.assign(Cus30DeviceAdapter::kVoiceCount, {});

    ResetState();
    RunBootWarmup();
}

void NamcoCus60Machine::ResetState() {
    ram_.fill(0);
    cus30_->Reset();
    mcu_->ClearInternalRam();
    mcu_->ClearPowerOnState();
    mcu_->Reset();
    cumulative_ticks_ = 0;
    mcu_cycles_done_ = 0;
    cus30_samples_done_ = 0;
    cus30_block_end_samples_ = 0;
    vblank_pulses_ = 0;
    irq_enabled_ = false;
    command_sent_since_reset_ = false;
    repeated_request_ = -1;
    input_port_select_ = 0xFF;
}

void NamcoCus60Machine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoCus60Machine::Shutdown() {}

std::vector<LogicalChannel>& NamcoCus60Machine::LogicalChannels() { return channels_; }

void NamcoCus60Machine::SyncCus30(std::uint64_t samples) {
    if (samples <= cus30_samples_done_) return;
    cus30_->Render(samples - cus30_samples_done_, cus30_scratch_);
    cus30_samples_done_ = samples;
}

void NamcoCus60Machine::RunMcuTo(std::uint64_t targetCycles) {
    const bool hold = board_ == Board::Baraduke;
    while (mcu_cycles_done_ < targetCycles) {
        const std::uint64_t want = targetCycles - mcu_cycles_done_;
        const std::uint64_t chunk = hold ? std::min<std::uint64_t>(want, 32) : want;
        const std::uint64_t serviced = hold ? mcu_->Snapshot().irq1ServiceCount : 0;
        const std::uint64_t used = mcu_->Execute(chunk);
        mcu_cycles_done_ += used;
        if (hold && mcu_->Snapshot().irq1ServiceCount > serviced) {
            mcu_->SetInputLine(Hd63701InputLine::Irq1, Hd63701InputLineState::Clear);
        }
        if (used == 0) break;
    }
}

void NamcoCus60Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : cus30_scratch_) buffer.clear();

    cumulative_ticks_ += duration.ticks;
    cus30_block_end_samples_ = cumulative_ticks_ * kCus30ClockRate.hz / kNativeRuntimeTickRateHz;

    const std::uint64_t pulses = (cumulative_ticks_ + kVblankPeriodTicks - first_vblank_tick_) / kVblankPeriodTicks;
    if (pulses > vblank_pulses_) {
        vblank_pulses_ = pulses;
        if (repeated_request_ >= 0) cus30_->Write8(static_cast<std::uint16_t>(kRequestTableOffset + repeated_request_), 0x01);
        if (board_ == Board::Baraduke || irq_enabled_) {
            mcu_->SetInputLine(Hd63701InputLine::Irq1, Hd63701InputLineState::Assert);
        }
    }

    RunMcuTo(mcu_clock_converter_.TicksToCycles(EmuDuration(cumulative_ticks_)));
    SyncCus30(cus30_block_end_samples_);

    if (sink != nullptr) {
        for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
            sink->WriteSamples(channels_[v].Id, cus30_scratch_[v].data(), cus30_scratch_[v].size());
        }
    }
    UpdateChannelStereoRouting();
}

void NamcoCus60Machine::UpdateChannelStereoRouting() {
    // These boards drive the CUS30 in its mono mode: only the left volume register of each voice is used and the
    // result goes to one speaker, so the voice sits in the centre at lv / 15 of the full level.
    for (std::uint32_t v = 0; v < Cus30DeviceAdapter::kVoiceCount; ++v) {
        LogicalChannel& channel = channels_[v];
        channel.RoutingGain = kCus30RoutingGain * (static_cast<float>(cus30_->VoiceVolumeLeft(v)) / 15.0f);
        if (!channel.PanOverridden) channel.Pan = 0.0f;
    }
}

void NamcoCus60Machine::RunBootWarmup() {
    // Small blocks, so that the vblank and the MCU's own start-up never fall into one huge step.
    for (std::uint64_t rendered = 0; rendered < kBootWarmupFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
}

void NamcoCus60Machine::SendCommand(const MusicCommand& command) {
    // A control track (the Music Stop) makes no request: the sound program has no "silence everything" request, so the
    // Machine goes back to the state after its start-up run, which is silent.
    if ((command.Auxiliary & kControlTrackBit) != 0) {
        if (command_sent_since_reset_) Reset();
        return;
    }
    // The sound driver has no "silence everything" request: start from the power-on state once something
    // has been requested.
    if (command_sent_since_reset_) Reset();
    for (std::uint16_t i = 0; i < kRequestTableSize; ++i) {
        cus30_->Write8(static_cast<std::uint16_t>(kRequestTableOffset + i), 0x00);
    }
    const std::uint32_t number = command.Value;
    cus30_->Write8(static_cast<std::uint16_t>(kRequestTableOffset + number), 0x01);
    repeated_request_ = (command.Auxiliary & kRepeatRequestBit) != 0 ? static_cast<int>(number) : -1;
    command_sent_since_reset_ = true;
}

bool NamcoCus60Machine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    return command.Kind != MusicCommandKind::Effect && command.Value <= kMaxRequestNumber;
}

void NamcoCus60Machine::OnPanOverrideCleared(std::uint32_t) {}
