// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/model2.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/sega/model2/model2_scsp_machine.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace {

bool ParseHexByte(std::string_view text, std::uint8_t& value) {
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) text.remove_prefix(2);
    unsigned parsed = 0;
    if (text.empty() || text.size() > 2) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed, 16);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size()) return false;
    value = static_cast<std::uint8_t>(parsed);
    return true;
}

}  // namespace

Model2ScspMachineInputs AssembleModel2ScspMachineInputs(const MachineResources& resources) {
    Model2ScspMachineInputs inputs;
    if (resources.Count() == 0) return inputs;

    const ResolvedResource* program = resources.Find("audiocpu");
    if (program == nullptr) throw std::runtime_error("Model 2: required resource \"audiocpu\" is missing");
    // The ROMs are loaded as 16-bit words with the bytes of each word swapped.
    auto load = [](const ResolvedResource& rom, std::vector<std::uint8_t>& out, std::size_t at) {
        for (std::size_t i = 0; i + 1 < rom.Size() && at + i + 1 < out.size(); i += 2) {
            out[at + i] = rom.Data()[i + 1];
            out[at + i + 1] = rom.Data()[i];
        }
    };
    inputs.program.assign(Model2ScspMachine::kProgramRomSize, 0);
    load(*program, inputs.program, 0);

    inputs.samples.assign(Model2ScspMachine::kSampleRomSize, 0);
    static const char* const names[4] = {"smp0", "smp1", "smp2", "smp3"};
    for (std::size_t i = 0; i < 4; ++i) {
        if (const ResolvedResource* rom = resources.Find(names[i])) load(*rom, inputs.samples, i * 0x200000);
    }

    const ResolvedResource* driver = resources.Find("driver_xml");
    if (driver == nullptr) throw std::runtime_error("Model 2: the game XML needs a <driver> element");
    std::string error;
    if (!ParseModel1DriverConfig(std::string_view(reinterpret_cast<const char*>(driver->Data()), driver->Size()), inputs.driver, &error))
        throw std::runtime_error("Model 2: " + error);
    return inputs;
}

Model2ScspMachine::Model2ScspMachine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> samples, Model1DriverConfig driver)
    : program_(std::move(program)),
      samples_(std::move(samples)),
      driver_(std::move(driver)),
      ram_(kRamSize, 0),
      clock_converter_(kNativeRuntimeTickRateHz, ClockRate{kCpuHz}) {}

Model2ScspMachine::~Model2ScspMachine() = default;

void Model2ScspMachine::Initialize() {
    cpu_ = std::make_unique<MameDerivedM68000Adapter>();
    cpu_->SetStandardTimings(true);
    cpu_->SetExactJumpTimings(true);
    cpu_->SetMemoryCallbacks([this](std::uint32_t address) { return Read(address); },
                             [this](std::uint32_t address, std::uint8_t value) { Write(address, value); });
    // The original takes the whole time of an instruction before it does the instruction's bus cycles: a timer that a write starts
    // counts from the end of the instruction, not from its start.
    cpu_->SetInstructionEndHook([this](int cycles) {
        if (timers_started_ == 0) return;
        const std::uint64_t delay = static_cast<std::uint64_t>(cycles);
        for (int i = 0; i < 3; ++i) {
            if ((timers_started_ & (1u << i)) != 0) scsp_->DelayTimer(i, delay);
        }
        timers_started_ = 0;
    });
    cpu_->SetWordHooks([this](std::uint32_t address, std::uint16_t& value) { return ReadWord(address, value); },
                       [this](std::uint32_t address, std::uint16_t value) { return WriteWord(address, value); });

    channels_.clear();
    for (std::uint32_t slot = 0; slot < kSlotCount; ++slot) {
        LogicalChannel channel;
        channel.Id = slot;
        channel.DeviceName = "YMF292-F";
        channel.ChannelName = "PCM " + std::to_string(slot + 1);
        channel.NativeSampleRate = kScspClockHz / ScspCore::kClockDivider;
        channel.RoutingGain = kRoutingGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t side = 0; side < 2; ++side) {
        LogicalChannel dsp;
        dsp.Id = kDspLeftChannel + side;
        dsp.DeviceName = "YMF292-F";
        dsp.ChannelName = side == 0 ? "DSP Left" : "DSP Right";
        dsp.NativeSampleRate = kScspClockHz / ScspCore::kClockDivider;
        dsp.RoutingGain = kRoutingGain;
        dsp.Pan = side == 0 ? -1.0f : 1.0f;
        dsp.DefaultPan = dsp.Pan;
        channels_.push_back(std::move(dsp));
    }
    scratch_.assign(kChannelCount, {});

    Reset();
}

void Model2ScspMachine::ResetState() {
    std::fill(ram_.begin(), ram_.end(), std::uint8_t{0});
    // The vector table (the stack pointer and the start address) is copied from the program ROM into the RAM that is at address 0.
    std::copy_n(program_.begin(), 16, ram_.begin());
    irq_lines_.fill(false);
    scsp_ = std::make_unique<ScspCore>(kScspClockHz, ScspMemory(&ram_), [this](int level, int state) {
        if (level >= 0 && level < 8) irq_lines_[level] = state != 0;
        UpdateInterruptLevel();
    }, kCyclesPerSample);
    midi_queue_.clear();
    midi_position_ = 0;
    next_byte_cycle_ = 0;
    cycles_ = 0;
    block_base_ = 0;
    cumulative_ticks_ = 0;
    samples_made_ = 0;
    command_sent_since_reset_ = false;
    timers_started_ = 0;
    channels_registered_ = false;
    for (auto& buffer : scratch_) buffer.clear();
    block_left_.fill(0.0);
    block_right_.fill(0.0);
    cpu_->SetInterruptLevel(0);
    cpu_->Reset();
}

void Model2ScspMachine::Reset() {
    ResetState();
    // The driver starts itself up (it clears its RAM and sets the chip up) before it takes the first message.
    RunTo(static_cast<std::uint64_t>(driver_.warmupMilliseconds) * (kCpuHz / 1000));
    for (auto& buffer : scratch_) buffer.clear();
    block_left_.fill(0.0);
    block_right_.fill(0.0);
    // The warmup is not part of the music: the first Render() continues from the end of it (the song is heard as soon as the driver makes it).
    cumulative_ticks_ = clock_converter_.CyclesToTicks(cycles_).ticks;
}

void Model2ScspMachine::Shutdown() {}

void Model2ScspMachine::UpdateInterruptLevel() {
    int level = 0;
    for (int i = 7; i >= 1; --i) {
        if (irq_lines_[i]) { level = i; break; }
    }
    cpu_->SetInterruptLevel(static_cast<std::uint8_t>(level));
}

std::uint8_t Model2ScspMachine::SampleByte(std::uint32_t address) const {
    return address < samples_.size() ? samples_[address] : std::uint8_t{0};
}

std::uint8_t Model2ScspMachine::Read(std::uint32_t address) {
    address &= 0xFFFFFF;
    if (address < kRamSize) return ram_[address];
    if (address >= 0x100000 && address < 0x101000) {
        const std::uint16_t word = scsp_->Read((address - 0x100000) >> 1);
        return (address & 1) ? static_cast<std::uint8_t>(word) : static_cast<std::uint8_t>(word >> 8);
    }
    if (address >= 0x600000 && address < 0x600000 + kProgramRomSize) return program_[address - 0x600000];
    if (address >= 0x800000) return SampleByte(address - 0x800000);
    return 0;
}

void Model2ScspMachine::Write(std::uint32_t address, std::uint8_t value) {
    address &= 0xFFFFFF;
    if (address < kRamSize) {
        ram_[address] = value;
        return;
    }
    if (address >= 0x100000 && address < 0x101000) {
        const std::uint32_t offset = address - 0x100000;
        const std::uint16_t data = (address & 1) ? value : static_cast<std::uint16_t>(value << 8);
        const std::uint16_t mask = (address & 1) ? 0x00FF : 0xFF00;
        if (scsp_observer_) scsp_observer_(AccessCycles(), offset & ~1u, data, mask);
        WriteScsp(offset, data, mask);
        return;
    }
    // 0x400000 is the sample bank register of boards with more than 8MB of samples: not needed here.
}

void Model2ScspMachine::WriteScsp(std::uint32_t offset, std::uint16_t data, std::uint16_t mask) {
    std::uint64_t before[3];
    for (int i = 0; i < 3; ++i) before[i] = scsp_->TimerDue(i);
    scsp_->SetNow(AccessCycles());
    scsp_->Write(offset >> 1, data, mask);
    for (int i = 0; i < 3; ++i) {
        if (scsp_->TimerDue(i) != before[i]) timers_started_ |= 1u << i;
    }
}

bool Model2ScspMachine::ReadWord(std::uint32_t address, std::uint16_t& value) {
    address &= 0xFFFFFF;
    if (address + 1 < kRamSize && (address & 1) == 0) {
        value = static_cast<std::uint16_t>((ram_[address] << 8) | ram_[address + 1]);
        return true;
    }
    if (address < 0x100000 || address >= 0x101000 || (address & 1) != 0) return false;
    value = scsp_->Read((address - 0x100000) >> 1);
    return true;
}

bool Model2ScspMachine::WriteWord(std::uint32_t address, std::uint16_t value) {
    address &= 0xFFFFFF;
    if (address + 1 < kRamSize && (address & 1) == 0) {
        ram_[address] = static_cast<std::uint8_t>(value >> 8);
        ram_[address + 1] = static_cast<std::uint8_t>(value);
        return true;
    }
    if (address < 0x100000 || address >= 0x101000 || (address & 1) != 0) return false;
    const std::uint32_t offset = address - 0x100000;
    if (scsp_observer_) scsp_observer_(AccessCycles(), offset, value, 0xFFFF);
    WriteScsp(offset, value, 0xFFFF);
    return true;
}

void Model2ScspMachine::MakeSample() {
    scsp_->MakeSample();
    const float gain = scsp_->MasterGain();
    for (std::uint32_t slot = 0; slot < kSlotCount; ++slot) {
        const float l = scsp_->SlotLeft(slot) * gain;
        const float r = scsp_->SlotRight(slot) * gain;
        scratch_[slot].push_back(l + r);
        block_left_[slot] += std::fabs(l);
        block_right_[slot] += std::fabs(r);
    }
    const float l = scsp_->EffectLeft() * gain;
    const float r = scsp_->EffectRight() * gain;
    scratch_[kDspLeftChannel].push_back(l);
    scratch_[kDspRightChannel].push_back(r);
}

void Model2ScspMachine::RunTo(std::uint64_t targetCycles) {
    while (cycles_ < targetCycles) {
        const std::uint64_t nextSample = (samples_made_ + 1) * kCyclesPerSample;
        std::uint64_t stop = std::min(targetCycles, nextSample);
        std::uint64_t arrival = 0;
        bool haveByte = false;
        if (midi_position_ < midi_queue_.size()) {
            arrival = std::max(midi_queue_[midi_position_].cycle, next_byte_cycle_) + kByteCycles;
            haveByte = true;
            if (arrival > cycles_) stop = std::min(stop, arrival);
        }
        const std::uint64_t timerDue = scsp_->NextTimerDue();
        if (timerDue != ScspCore::kNoTimer && timerDue > cycles_) stop = std::min(stop, timerDue);
        if (stop > cycles_) {
            block_base_ = cycles_;
            cpu_->Execute(stop - cycles_);
            // A 68000 that has stopped (a STOP waiting for an interrupt, or a double bus fault) consumes no cycles: the time passes all the same.
            const std::uint64_t consumed = cpu_->CyclesConsumedThisCall();
            cycles_ += consumed != 0 ? consumed : stop - cycles_;
        }
        scsp_->SetNow(cycles_);
        scsp_->RunTimers(cycles_);
        while (midi_position_ < midi_queue_.size()) {
            const std::uint64_t start = std::max(midi_queue_[midi_position_].cycle, next_byte_cycle_);
            if (cycles_ < start + kByteCycles) break;
            scsp_->MidiReceive(midi_queue_[midi_position_].value);
            UpdateInterruptLevel();
            ++midi_position_;
            next_byte_cycle_ = start + kByteCycles;
        }
        (void)haveByte;
        while (cycles_ >= (samples_made_ + 1) * kCyclesPerSample) {
            MakeSample();
            ++samples_made_;
        }
    }
}

void Model2ScspMachine::UpdateStereoRouting() {
    // The DSP pair stays hard panned; only the slots follow the pan their voices have in the block.
    for (std::uint32_t i = 0; i < kSlotCount; ++i) {
        LogicalChannel& channel = channels_[i];
        const double sum = block_left_[i] + block_right_[i];
        if (sum > 0.0 && !channel.PanOverridden) channel.Pan = static_cast<float>((block_right_[i] - block_left_[i]) / sum);
        block_left_[i] = 0.0;
        block_right_[i] = 0.0;
    }
}

void Model2ScspMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }

    cumulative_ticks_ += duration.ticks;
    const std::uint64_t target = clock_converter_.TicksToCycles(EmuDuration(cumulative_ticks_));
    RunTo(target);
    UpdateStereoRouting();

    if (sink != nullptr) {
        for (std::uint32_t i = 0; i < kChannelCount; ++i) {
            sink->WriteSamples(channels_[i].Id, scratch_[i].data(), scratch_[i].size());
        }
    }
    for (auto& buffer : scratch_) buffer.clear();
}

void Model2ScspMachine::BuildMessage(const MusicCommand& command, std::vector<std::uint8_t>& out) const {
    const unsigned number = (command.Auxiliary >> 4) & 7;
    const std::vector<std::string>& tokens = (number >= 1 && !driver_.messages[number].empty()) ? driver_.messages[number] : driver_.messages[0];
    for (const std::string& token : tokens) {
        if (token == "$S") {
            out.push_back(command.Value);
        } else if (token == "$V" || token == "$K") {
            const unsigned set = command.Auxiliary & 0x0Fu;
            const Model1DriverConfig::NoteSet noteSet = set >= 1 && set <= driver_.sets.size() ? driver_.sets[set - 1] : Model1DriverConfig::NoteSet{};
            out.push_back(token == "$V" ? noteSet.velocity : noteSet.status);
        } else {
            std::uint8_t byte = 0;
            ParseHexByte(token, byte);
            out.push_back(byte);
        }
    }
}

void Model2ScspMachine::SendMidiBytesForTest(const std::vector<std::uint8_t>& bytes) {
    if (midi_position_ >= midi_queue_.size()) {
        midi_queue_.clear();
        midi_position_ = 0;
    }
    for (std::uint8_t byte : bytes) midi_queue_.push_back({cycles_, byte});
}

void Model2ScspMachine::SendCommand(const MusicCommand& command) {
    // A track that stops the music (bit 7 of Auxiliary marks a control track), and any command after an earlier one,
    // start the sound board again from power-on: the driver has no command that silences every voice.
    if ((command.Auxiliary & 0x80) != 0) {
        Reset();
        return;
    }
    if (command_sent_since_reset_) Reset();
    std::vector<std::uint8_t> message;
    BuildMessage(command, message);
    SendMidiBytesForTest(message);
    command_sent_since_reset_ = true;
}

bool Model2ScspMachine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
