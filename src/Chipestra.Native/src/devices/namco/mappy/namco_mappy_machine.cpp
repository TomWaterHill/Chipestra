// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_mappy_machine.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <string>
#include <utility>

#include "pugixml/pugixml.hpp"

namespace {
constexpr std::uint16_t kSharedStart = 0x0000;
constexpr std::uint16_t kSharedEnd = 0x03FF;
constexpr std::uint16_t kLatchStart = 0x2000;
constexpr std::uint16_t kLatchEnd = 0x200F;
// The sound CPU executes 64 cycles in one chip clock (1.536MHz / 24kHz).
constexpr std::uint64_t kCpuCyclesPerChipClock = 64;
}  // namespace

bool NamcoMappyMachine::ParseDriverConfig(const std::string& driverXml, DriverConfig& out, std::string* error) {
    out = DriverConfig{};
    auto fail = [&](const std::string& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    pugi::xml_document doc;
    const pugi::xml_parse_result parsed = doc.load_buffer(driverXml.data(), driverXml.size(), pugi::parse_default, pugi::encoding_utf8);
    if (!parsed) return fail(std::string("<driver>: ") + parsed.description());
    const pugi::xml_node node = doc.child("driver");
    if (!node) return fail("no <driver> element");
    auto number = [&](const char* name, std::uint32_t& value) {
        const pugi::xml_attribute attribute = node.attribute(name);
        if (!attribute) return true;
        const std::string_view text = attribute.value();
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 10);
        return !text.empty() && result.ec == std::errc() && result.ptr == text.data() + text.size() && value <= 10000;
    };
    if (!number("sub_reset_ms", out.subResetMs)) return fail("<driver sub_reset_ms>: expected a number of milliseconds (0-10000)");
    if (!number("sub_release_ms", out.subReleaseMs)) return fail("<driver sub_release_ms>: expected a number of milliseconds (0-10000)");
    if (const pugi::xml_attribute handshake = node.attribute("handshake")) {
        const std::string_view text = handshake.value();
        if (text != "true" && text != "false") return fail("<driver handshake>: expected true or false");
        out.handshake = text == "true";
    }
    if (const pugi::xml_attribute requests = node.attribute("requests")) {
        const std::string_view text = requests.value();
        const std::string digits(text);
        char* end = nullptr;
        const unsigned long address = std::strtoul(digits.c_str(), &end, 0);
        if (digits.empty() || *end != '\0' || address < kRegisterWindowSize || address >= kSharedRamSize) {
            return fail("<driver requests>: expected one offset of the shared RAM (0x40-0x3FF)");
        }
        out.extraRequestOffset = static_cast<std::uint32_t>(address);
    }
    return true;
}

NamcoMappyMachine::NamcoMappyMachine(std::vector<std::uint8_t> sub_rom, std::vector<std::uint8_t> wave_rom, DriverConfig driver, Board board)
    : sub_rom_(std::move(sub_rom)),
      wave_rom_(std::move(wave_rom)),
      driver_(driver),
      board_(board),
      cpu_clock_converter_(kNativeRuntimeTickRateHz, kCpuClockRate) {
    if (IsToypopFamily()) {
        vblank_period_ticks_ = 3200;  // 60 Hz
        first_vblank_tick_ = vblank_period_ticks_;
    }
    wave_rom_.resize(kWaveRomSize, 0);
    if (sub_rom_.size() > 0x10000) sub_rom_.resize(0x10000);
}

NamcoMappyMachine::~NamcoMappyMachine() = default;

std::uint8_t NamcoMappyMachine::CpuRead(std::uint16_t address) {
    if (address <= kSharedEnd) {
        if (address < kRegisterWindowSize) {
            SyncChip(std::min<std::uint64_t>((cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / kCpuCyclesPerChipClock, chip_block_end_samples_));
            return chip_->ReadRegister(address);
        }
        return shared_ram_[address];
    }
    // The program ROM sits at the top of the address space.
    const std::size_t romStart = 0x10000 - sub_rom_.size();
    if (address >= romStart) return sub_rom_[address - romStart];
    return 0x00;  // unmapped
}

void NamcoMappyMachine::CpuWrite(std::uint16_t address, std::uint8_t value) {
    if (address <= kSharedEnd) {
        if (address < kRegisterWindowSize) {
            SyncChip(std::min<std::uint64_t>((cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / kCpuCyclesPerChipClock, chip_block_end_samples_));
            chip_->WriteRegister(address, value);
            if (register_observer_) register_observer_(address, value);
            return;
        }
        shared_ram_[address] = value;
        return;
    }
    if (board_ == Board::Gaplus && address >= 0x4000 && address <= 0x7FFF) {
        // Interrupt enable: a write to the lower half enables, to the upper half disables.
        irq_enabled_ = address < 0x6000;
        if (!irq_enabled_) cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Clear);
        return;
    }
    if (board_ == Board::Mappy && address >= kLatchStart && address <= kLatchEnd) {
        // An LS259 addressable latch: address bits 1-3 pick the output, address bit 0 is the data.
        const unsigned output = (address >> 1) & 7;
        const bool state = (address & 1) != 0;
        if (output == 0) {  // sub CPU interrupt enable
            irq_enabled_ = state;
            if (!state) cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Clear);
        } else if (output == 3) {  // sound enable
            SyncChip(std::min<std::uint64_t>((cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / kCpuCyclesPerChipClock, chip_block_end_samples_));
            chip_->SetSoundEnable(state);
        }
    }
}

void NamcoMappyMachine::Initialize() {
    auto cpu = std::make_unique<MameDerivedM6809Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    auto chip = std::make_unique<NamcoWsgDeviceAdapter>(NamcoWsgDeviceAdapter::Type::Namco15xx, wave_rom_);
    chip_ = chip.get();
    chip_->Configure(static_cast<std::uint32_t>(chip_clock_hz_));
    device_manager_.Add(std::move(chip));

    cpu_->SetMemoryCallbacks([this](std::uint16_t addr) { return CpuRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { CpuWrite(addr, value); });

    channels_.clear();
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel channel;
        channel.Id = v;
        channel.DeviceName = "15XX";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(chip_clock_hz_) * chip_->OutputSamplesPerClock();
        channel.RoutingGain = kRoutingGain;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    chip_scratch_.assign(chip_->VoiceCount(), {});

    ResetState();
    RunBootWarmup();
}

void NamcoMappyMachine::ResetState() {
    shared_ram_.fill(0);
    chip_->Reset();
    cpu_->Reset();
    cumulative_ticks_ = 0;
    cpu_cycles_done_ = 0;
    chip_samples_done_ = 0;
    chip_block_end_samples_ = 0;
    vblank_pulses_ = 0;
    irq_enabled_ = IsToypopFamily();
    irq_hold_pending_ = false;
    cpu_held_ = false;
    handshake_stage_ = 0;
    command_sent_since_reset_ = false;
    repeated_offset_ = -1;
    cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Clear);
}

void NamcoMappyMachine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoMappyMachine::Shutdown() {}

std::vector<LogicalChannel>& NamcoMappyMachine::LogicalChannels() { return channels_; }

void NamcoMappyMachine::SyncChip(std::uint64_t samples) {
    if (samples <= chip_samples_done_) return;
    chip_->Render(samples - chip_samples_done_, chip_scratch_);
    chip_samples_done_ = samples;
}

void NamcoMappyMachine::SetSubCpuResetForTest(bool held) {
    if (held == cpu_held_) return;
    cpu_held_ = held;
    if (held) {
        irq_enabled_ = IsToypopFamily();
        // A held interrupt stays pending across the reset on the Toypop boards.
        if (!IsToypopFamily()) {
            irq_hold_pending_ = false;
            cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Clear);
        }
    } else {
        cpu_->Reset();
        if (IsToypopFamily()) {
            // The 60 Hz timer interrupt of the sound processor restarts when the processor is reset.
            first_vblank_tick_ = cumulative_ticks_ + vblank_period_ticks_ + 192;
            vblank_pulses_ = 0;
        }
    }
}

void NamcoMappyMachine::RunCpuTo(std::uint64_t targetCycles) {
    if (cpu_held_) {
        cpu_cycles_done_ = std::max(cpu_cycles_done_, targetCycles);
        return;
    }
    if (irq_hold_pending_) RunHeldInterrupt(targetCycles);
    while (cpu_cycles_done_ < targetCycles) {
        const std::uint64_t used = cpu_->Execute(targetCycles - cpu_cycles_done_);
        cpu_cycles_done_ += used;
        if (used == 0) break;
    }
}

// A held interrupt line (Toypop) drops when the CPU takes the interrupt: step instruction by instruction until it does.
void NamcoMappyMachine::RunHeldInterrupt(std::uint64_t targetCycles) {
    while (irq_hold_pending_ && cpu_cycles_done_ < targetCycles) {
        const std::uint64_t before = cpu_->Snapshot().irqServiceCount;
        const std::uint64_t used = cpu_->Execute(1);
        cpu_cycles_done_ += used;
        if (cpu_->Snapshot().irqServiceCount != before) {
            irq_hold_pending_ = false;
            cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Clear);
        }
        if (used == 0) break;
    }
}

void NamcoMappyMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : chip_scratch_) buffer.clear();

    // Power-on sequence of the main board: the sound CPU is reset once more after its first run.
    if (driver_.subReleaseMs > 0) {
        const std::uint64_t resetTick = static_cast<std::uint64_t>(driver_.subResetMs) * kNativeRuntimeTickRateHz / 1000;
        const std::uint64_t releaseTick = static_cast<std::uint64_t>(driver_.subReleaseMs) * kNativeRuntimeTickRateHz / 1000;
        if (cumulative_ticks_ >= resetTick && cumulative_ticks_ < releaseTick) SetSubCpuResetForTest(true);
        if (cumulative_ticks_ >= releaseTick) SetSubCpuResetForTest(false);
    }
    if (driver_.handshake || board_ == Board::Gaplus) RunHandshake();
    cumulative_ticks_ += duration.ticks;
    chip_block_end_samples_ = cumulative_ticks_ * chip_clock_hz_ / kNativeRuntimeTickRateHz;

    const std::uint64_t pulses = (cumulative_ticks_ + vblank_period_ticks_ - first_vblank_tick_) / vblank_period_ticks_;
    if (pulses > vblank_pulses_) {
        vblank_pulses_ = pulses;
        if (repeated_offset_ >= 0) shared_ram_[repeated_offset_] = repeated_value_;
        if (irq_enabled_) {
            cpu_->SetInputLine(M6809InputLine::Irq, M6809InputLineState::Assert);
            if (IsToypopFamily()) irq_hold_pending_ = true;
        }
    }

    RunCpuTo(cpu_clock_converter_.TicksToCycles(EmuDuration(cumulative_ticks_)));
    SyncChip(chip_block_end_samples_);

    if (sink != nullptr) {
        for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
            sink->WriteSamples(channels_[v].Id, chip_scratch_[v].data(), chip_scratch_[v].size());
        }
    }
    UpdateChannelRouting();
}

void NamcoMappyMachine::RunHandshake() {
    // The sound program checks its ROM, answers with two bytes at 0x42/0x43, and starts once the main CPU has sent the
    // start word. The words are 'CK' / 'OK' and 'G' 'O' (ASCII).
    if (board_ == Board::Gaplus) {
        // The sound program waits for 0x11 at offset 0x40 before it clears its RAM and starts.
        if (handshake_stage_ == 0) {
            shared_ram_[0x40] = 0x11;
            handshake_stage_ = 2;
        }
        return;
    }
    if (handshake_stage_ == 0) {
        shared_ram_[0x40] = 0x43;
        shared_ram_[0x41] = 0x4B;
        handshake_stage_ = 1;
    } else if (handshake_stage_ == 1 && shared_ram_[0x42] == 0x4F && shared_ram_[0x43] == 0x4B) {
        shared_ram_[0x40] = 0x47;
        shared_ram_[0x41] = 0x4F;
        handshake_stage_ = 2;
    }
}

void NamcoMappyMachine::UpdateChannelRouting() {
    // The chip drives one mono speaker: a voice sits in the centre at volume / 15 of the full level.
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel& channel = channels_[v];
        channel.RoutingGain = kRoutingGain * (static_cast<float>(chip_->VoiceVolume(v)) / 15.0f);
        if (!channel.PanOverridden) channel.Pan = 0.0f;
    }
}

void NamcoMappyMachine::RunBootWarmup() {
    for (std::uint64_t rendered = 0; rendered < kBootWarmupFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
}

void NamcoMappyMachine::SendCommand(const MusicCommand& command) {
    // A control track (the Music Stop) makes no request: the sound program has no "silence everything" request, so the
    // Machine goes back to the state after its start-up run, which is silent.
    if ((command.Auxiliary & kControlTrackBit) != 0) {
        if (command_sent_since_reset_) Reset();
        return;
    }
    // The sound program has no "silence everything" request: start from the power-on state once something was requested.
    if (command_sent_since_reset_) Reset();
    // Value is the request slot of the shared RAM. The low four bits of Auxiliary are the number the main CPU writes into
    // it (0 stands for 1).
    const std::uint32_t offset = command.Value;
    const std::uint8_t number = (command.Auxiliary & 0x0F) != 0 ? (command.Auxiliary & 0x0F) : 1;
    if (offset >= kRegisterWindowSize && offset < kSharedRamSize) shared_ram_[offset] = number;
    if ((command.Auxiliary & kExtraRequestBit) != 0 && driver_.extraRequestOffset != 0) shared_ram_[driver_.extraRequestOffset] = 1;
    repeated_offset_ = (command.Auxiliary & kRepeatRequestBit) != 0 ? static_cast<int>(offset) : -1;
    repeated_value_ = number;
    command_sent_since_reset_ = true;
}

bool NamcoMappyMachine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    return command.Kind != MusicCommandKind::Effect && command.Value >= kRegisterWindowSize;
}

void NamcoMappyMachine::OnPanOverrideCleared(std::uint32_t) {}
