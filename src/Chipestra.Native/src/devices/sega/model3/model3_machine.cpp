// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/model3.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/sega/model3/model3_machine.h"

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

// The ROMs are loaded as 16-bit words with the bytes of each word swapped.
void LoadSwapped(const ResolvedResource& rom, std::vector<std::uint8_t>& out, std::size_t at) {
    for (std::size_t i = 0; i + 1 < rom.Size() && at + i + 1 < out.size(); i += 2) {
        out[at + i] = rom.Data()[i + 1];
        out[at + i + 1] = rom.Data()[i];
    }
}

}  // namespace

Model3MachineInputs AssembleModel3MachineInputs(const MachineResources& resources, Model3Dsb dsbKind) {
    Model3MachineInputs inputs;
    if (resources.Count() == 0) return inputs;

    const ResolvedResource* program = resources.Find("audiocpu");
    if (program == nullptr) throw std::runtime_error("Model 3: required resource \"audiocpu\" is missing");
    inputs.program.assign(Model3Machine::kProgramRomSize, 0);
    LoadSwapped(*program, inputs.program, 0);

    static const char* const names[4] = {"smp0", "smp1", "smp2", "smp3"};
    std::size_t sampleBanks = 2;
    for (std::size_t i = 2; i < 4; ++i) {
        if (resources.Find(names[i]) != nullptr) sampleBanks = i + 1;
    }
    inputs.samples.assign(sampleBanks * Model3Machine::kSampleBankSize, 0);
    for (std::size_t i = 0; i < 4; ++i) {
        if (const ResolvedResource* rom = resources.Find(names[i])) LoadSwapped(*rom, inputs.samples, i * Model3Machine::kSampleBankSize);
    }

    if (dsbKind != Model3Dsb::None) {
        const ResolvedResource* dsbProgram = resources.Find("dsbcpu");
        if (dsbProgram == nullptr) throw std::runtime_error("Model 3: required resource \"dsbcpu\" is missing");
        if (dsbKind == Model3Dsb::M68k) {
            inputs.dsbProgram.assign(0x20000, 0);
            LoadSwapped(*dsbProgram, inputs.dsbProgram, 0);
        } else {
            inputs.dsbProgram.assign(dsbProgram->Data(), dsbProgram->Data() + dsbProgram->Size());
        }
        static const char* const mpegNames[4] = {"mpeg0", "mpeg1", "mpeg2", "mpeg3"};
        for (const char* name : mpegNames) {
            if (const ResolvedResource* rom = resources.Find(name)) inputs.mpegRom.insert(inputs.mpegRom.end(), rom->Data(), rom->Data() + rom->Size());
        }
        if (inputs.mpegRom.empty()) throw std::runtime_error("Model 3: the digital sound board needs the resources \"mpeg0\" and following");
    }

    const ResolvedResource* driver = resources.Find("driver_xml");
    if (driver == nullptr) throw std::runtime_error("Model 3: the game XML needs a <driver> element");
    std::string error;
    if (!ParseModel1DriverConfig(std::string_view(reinterpret_cast<const char*>(driver->Data()), driver->Size()), inputs.driver, &error, kModel3DefaultWarmupMilliseconds))
        throw std::runtime_error("Model 3: " + error);
    return inputs;
}

Model3Machine::Model3Machine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> samples, Model1DriverConfig driver, Model3Dsb dsbKind,
                             std::vector<std::uint8_t> dsbProgram, std::vector<std::uint8_t> mpegRom)
    : program_(std::move(program)),
      samples_(std::move(samples)),
      driver_(std::move(driver)),
      dsb_kind_(dsbKind),
      dsb_program_(std::move(dsbProgram)),
      mpeg_rom_(std::move(mpegRom)),
      clock_converter_(kNativeRuntimeTickRateHz, ClockRate{kCpuHz}) {
    for (auto& ram : ram_) ram.assign(kRamSize, 0);
}

Model3Machine::~Model3Machine() = default;

void Model3Machine::Initialize() {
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
            if ((timers_started_ & (1u << i)) != 0) scsp_[0]->DelayTimer(i, delay);
        }
        timers_started_ = 0;
    });
    cpu_->SetWordHooks([this](std::uint32_t address, std::uint16_t& value) { return ReadWord(address, value); },
                       [this](std::uint32_t address, std::uint16_t value) { return WriteWord(address, value); });

    if (dsb_kind_ == Model3Dsb::Z80) dsb_ = std::make_unique<Dsb1Unit>(std::move(dsb_program_), std::move(mpeg_rom_));
    else if (dsb_kind_ == Model3Dsb::M68k) dsb_ = std::make_unique<Dsb2Unit>(std::move(dsb_program_), std::move(mpeg_rom_));

    channels_.clear();
    for (std::uint32_t chip = 0; chip < kScspCount; ++chip) {
        const std::string device = "YMF292-F #" + std::to_string(chip + 1);
        for (std::uint32_t slot = 0; slot < kSlotCount; ++slot) {
            LogicalChannel channel;
            channel.Id = chip * kSlotCount + slot;
            channel.DeviceName = device;
            channel.ChannelName = "PCM " + std::to_string(slot + 1);
            channel.NativeSampleRate = kScspClockHz / ScspCore::kClockDivider;
            channel.RoutingGain = kRoutingGain;
            channels_.push_back(std::move(channel));
        }
    }
    for (std::uint32_t chip = 0; chip < kScspCount; ++chip) {
        for (std::uint32_t side = 0; side < 2; ++side) {
            LogicalChannel dsp;
            dsp.Id = kDspBase + chip * 2 + side;
            dsp.DeviceName = "YMF292-F #" + std::to_string(chip + 1);
            dsp.ChannelName = side == 0 ? "DSP Left" : "DSP Right";
            dsp.NativeSampleRate = kScspClockHz / ScspCore::kClockDivider;
            dsp.RoutingGain = kRoutingGain;
            dsp.Pan = side == 0 ? -1.0f : 1.0f;
            dsp.DefaultPan = dsp.Pan;
            channels_.push_back(std::move(dsp));
        }
    }
    if (dsb_ != nullptr) {
        for (std::uint32_t side = 0; side < 2; ++side) {
            LogicalChannel mpeg;
            mpeg.Id = kMpegBase + side;
            mpeg.DeviceName = dsb_kind_ == Model3Dsb::Z80 ? "DSB1" : "DSB2";
            mpeg.ChannelName = side == 0 ? "Left" : "Right";
            mpeg.NativeSampleRate = DsbUnit::kOutputRate;
            mpeg.RoutingGain = kRoutingGain;
            mpeg.Pan = side == 0 ? -1.0f : 1.0f;
            mpeg.DefaultPan = mpeg.Pan;
            channels_.push_back(std::move(mpeg));
        }
    }
    scratch_.assign(channels_.size(), {});

    Reset();
}

void Model3Machine::ResetState() {
    for (auto& ram : ram_) std::fill(ram.begin(), ram.end(), std::uint8_t{0});
    // The vector table (the stack pointer and the start address) is copied from the program ROM into the RAM that is at address 0.
    std::copy_n(program_.begin(), 16, ram_[0].begin());
    sample_bank_low_ = true;
    irq_lines_.fill(false);
    for (std::uint32_t chip = 0; chip < kScspCount; ++chip) {
        if (chip == 0) {
            scsp_[chip] = std::make_unique<ScspCore>(kScspClockHz, ScspMemory(&ram_[chip]), [this](int level, int state) {
                if (level >= 0 && level < 8) irq_lines_[level] = state != 0;
                UpdateInterruptLevel();
            }, kCyclesPerSample);
        } else {
            // The second chip's interrupt line is not connected.
            scsp_[chip] = std::make_unique<ScspCore>(kScspClockHz, ScspMemory(&ram_[chip]), [](int, int) {}, kCyclesPerSample);
        }
    }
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
    if (dsb_ != nullptr) dsb_->Reset();
    cpu_->SetInterruptLevel(0);
    cpu_->Reset();
}

void Model3Machine::Reset() {
    ResetState();
    // The driver starts itself up (it clears its RAM and sets the chips up) before it takes the first message.
    RunTo(static_cast<std::uint64_t>(driver_.warmupMilliseconds) * (kCpuHz / 1000));
    for (auto& buffer : scratch_) buffer.clear();
    if (dsb_ != nullptr) {
        dsb_->Left().clear();
        dsb_->Right().clear();
    }
    block_left_.fill(0.0);
    block_right_.fill(0.0);
    // The warmup is not part of the music: the first Render() continues from the end of it (the song is heard as soon as the driver makes it).
    cumulative_ticks_ = clock_converter_.CyclesToTicks(cycles_).ticks;
}

void Model3Machine::Shutdown() {}

void Model3Machine::UpdateInterruptLevel() {
    int level = 0;
    for (int i = 7; i >= 1; --i) {
        if (irq_lines_[i]) { level = i; break; }
    }
    cpu_->SetInterruptLevel(static_cast<std::uint8_t>(level));
}

std::uint8_t Model3Machine::SampleByte(std::uint32_t index) const {
    return index < samples_.size() ? samples_[index] : std::uint8_t{0};
}

std::uint8_t Model3Machine::Read(std::uint32_t address) {
    address &= 0xFFFFFF;
    if (address < kRamSize) return ram_[0][address];
    if (address >= 0x100000 && address < 0x101000) {
        const std::uint16_t word = scsp_[0]->Read((address - 0x100000) >> 1);
        return (address & 1) ? static_cast<std::uint8_t>(word) : static_cast<std::uint8_t>(word >> 8);
    }
    if (address >= 0x200000 && address < 0x200000 + kRamSize) return ram_[1][address - 0x200000];
    if (address >= 0x300000 && address < 0x301000) {
        const std::uint16_t word = scsp_[1]->Read((address - 0x300000) >> 1);
        return (address & 1) ? static_cast<std::uint8_t>(word) : static_cast<std::uint8_t>(word >> 8);
    }
    if (address >= 0x600000 && address < 0x600000 + kProgramRomSize) return program_[address - 0x600000];
    if (address >= 0x800000 && address < 0xA00000) return SampleByte(address - 0x800000);
    if (address >= 0xA00000 && address < 0xE00000) return SampleByte((sample_bank_low_ ? 0x200000u : 0x800000u) + (address - 0xA00000));
    if (address >= 0xE00000) return SampleByte((sample_bank_low_ ? 0x600000u : 0xA00000u) + (address - 0xE00000));
    return 0;
}

void Model3Machine::Write(std::uint32_t address, std::uint8_t value) {
    address &= 0xFFFFFF;
    if (address < kRamSize) {
        ram_[0][address] = value;
        return;
    }
    if (address >= 0x200000 && address < 0x200000 + kRamSize) {
        ram_[1][address - 0x200000] = value;
        return;
    }
    for (std::uint32_t chip = 0; chip < kScspCount; ++chip) {
        const std::uint32_t base = 0x100000 + chip * 0x200000;
        if (address >= base && address < base + 0x1000) {
            const std::uint32_t offset = address - base;
            const std::uint16_t data = (address & 1) ? value : static_cast<std::uint16_t>(value << 8);
            const std::uint16_t mask = (address & 1) ? 0x00FF : 0xFF00;
            if (scsp_observer_) scsp_observer_(chip, AccessCycles(), offset & ~1u, data, mask);
            WriteScsp(chip, offset, data, mask);
            return;
        }
    }
    if (address == 0x400000 || address == 0x400001) {
        // The sample bank latch: only a sample ROM of more than 8MB has a second half to choose.
        const std::uint16_t data = (address & 1) ? value : static_cast<std::uint16_t>(value << 8);
        if (samples_.size() > 0x800000) sample_bank_low_ = (data & 0x20) != 0;
    }
}

void Model3Machine::WriteScsp(std::uint32_t chip, std::uint32_t offset, std::uint16_t data, std::uint16_t mask) {
    ScspCore& scsp = *scsp_[chip];
    if (chip == 0) {
        std::uint64_t before[3];
        for (int i = 0; i < 3; ++i) before[i] = scsp.TimerDue(i);
        scsp.SetNow(AccessCycles());
        scsp.Write(offset >> 1, data, mask);
        for (int i = 0; i < 3; ++i) {
            if (scsp.TimerDue(i) != before[i]) timers_started_ |= 1u << i;
        }
    } else {
        scsp.SetNow(AccessCycles());
        scsp.Write(offset >> 1, data, mask);
    }
}

bool Model3Machine::ReadWord(std::uint32_t address, std::uint16_t& value) {
    address &= 0xFFFFFF;
    if ((address & 1) != 0) return false;
    if (address + 1 < kRamSize) {
        value = static_cast<std::uint16_t>((ram_[0][address] << 8) | ram_[0][address + 1]);
        return true;
    }
    if (address >= 0x200000 && address + 1 < 0x200000 + kRamSize) {
        value = static_cast<std::uint16_t>((ram_[1][address - 0x200000] << 8) | ram_[1][address - 0x200000 + 1]);
        return true;
    }
    if (address >= 0x100000 && address < 0x101000) {
        value = scsp_[0]->Read((address - 0x100000) >> 1);
        return true;
    }
    if (address >= 0x300000 && address < 0x301000) {
        value = scsp_[1]->Read((address - 0x300000) >> 1);
        return true;
    }
    return false;
}

bool Model3Machine::WriteWord(std::uint32_t address, std::uint16_t value) {
    address &= 0xFFFFFF;
    if ((address & 1) != 0) return false;
    if (address + 1 < kRamSize) {
        ram_[0][address] = static_cast<std::uint8_t>(value >> 8);
        ram_[0][address + 1] = static_cast<std::uint8_t>(value);
        return true;
    }
    if (address >= 0x200000 && address + 1 < 0x200000 + kRamSize) {
        ram_[1][address - 0x200000] = static_cast<std::uint8_t>(value >> 8);
        ram_[1][address - 0x200000 + 1] = static_cast<std::uint8_t>(value);
        return true;
    }
    for (std::uint32_t chip = 0; chip < kScspCount; ++chip) {
        const std::uint32_t base = 0x100000 + chip * 0x200000;
        if (address >= base && address < base + 0x1000) {
            const std::uint32_t offset = address - base;
            if (scsp_observer_) scsp_observer_(chip, AccessCycles(), offset, value, 0xFFFF);
            WriteScsp(chip, offset, value, 0xFFFF);
            return true;
        }
    }
    if (address == 0x400000) {
        if (samples_.size() > 0x800000) sample_bank_low_ = (value & 0x20) != 0;
        return true;
    }
    return false;
}

void Model3Machine::MakeSample() {
    for (std::uint32_t chip = 0; chip < kScspCount; ++chip) {
        ScspCore& scsp = *scsp_[chip];
        scsp.MakeSample();
        const float gain = scsp.MasterGain();
        for (std::uint32_t slot = 0; slot < kSlotCount; ++slot) {
            const std::uint32_t id = chip * kSlotCount + slot;
            const float l = scsp.SlotLeft(slot) * gain;
            const float r = scsp.SlotRight(slot) * gain;
            scratch_[id].push_back(l + r);
            block_left_[id] += std::fabs(l);
            block_right_[id] += std::fabs(r);
        }
        const float l = scsp.EffectLeft() * gain;
        const float r = scsp.EffectRight() * gain;
        scratch_[kDspBase + chip * 2].push_back(l);
        scratch_[kDspBase + chip * 2 + 1].push_back(r);
    }
}

void Model3Machine::RunTo(std::uint64_t targetCycles) {
    while (cycles_ < targetCycles) {
        const std::uint64_t nextSample = (samples_made_ + 1) * kCyclesPerSample;
        std::uint64_t stop = std::min(targetCycles, nextSample);
        if (midi_position_ < midi_queue_.size()) {
            const std::uint64_t arrival = std::max(midi_queue_[midi_position_].cycle, next_byte_cycle_) + kByteCycles;
            if (arrival > cycles_) stop = std::min(stop, arrival);
        }
        const std::uint64_t timerDue = scsp_[0]->NextTimerDue();
        if (timerDue != ScspCore::kNoTimer && timerDue > cycles_) stop = std::min(stop, timerDue);
        if (stop > cycles_) {
            block_base_ = cycles_;
            cpu_->Execute(stop - cycles_);
            // A 68000 that has stopped (a STOP waiting for an interrupt, or a double bus fault) consumes no cycles: the time passes all the same.
            const std::uint64_t consumed = cpu_->CyclesConsumedThisCall();
            cycles_ += consumed != 0 ? consumed : stop - cycles_;
        }
        scsp_[0]->SetNow(cycles_);
        scsp_[0]->RunTimers(cycles_);
        if (dsb_ != nullptr) dsb_->RunTo(cycles_);
        while (midi_position_ < midi_queue_.size()) {
            const std::uint64_t start = std::max(midi_queue_[midi_position_].cycle, next_byte_cycle_);
            if (cycles_ < start + kByteCycles) break;
            const std::uint8_t byte = midi_queue_[midi_position_].value;
            scsp_[0]->MidiReceive(byte);
            UpdateInterruptLevel();
            if (dsb_ != nullptr) dsb_->Receive(byte);
            ++midi_position_;
            next_byte_cycle_ = start + kByteCycles;
        }
        while (cycles_ >= (samples_made_ + 1) * kCyclesPerSample) {
            MakeSample();
            ++samples_made_;
        }
    }
}

void Model3Machine::UpdateStereoRouting() {
    // The DSP pairs stay hard panned; only the slots follow the pan their voices have in the block.
    for (std::uint32_t i = 0; i < kDspBase; ++i) {
        LogicalChannel& channel = channels_[i];
        const double sum = block_left_[i] + block_right_[i];
        if (sum > 0.0 && !channel.PanOverridden) channel.Pan = static_cast<float>((block_right_[i] - block_left_[i]) / sum);
        block_left_[i] = 0.0;
        block_right_[i] = 0.0;
    }
}

void Model3Machine::TakeDsbSamples() {
    if (dsb_ == nullptr) return;
    scratch_[kMpegBase].swap(dsb_->Left());
    scratch_[kMpegBase + 1].swap(dsb_->Right());
    dsb_->Left().clear();
    dsb_->Right().clear();
}

void Model3Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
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
    TakeDsbSamples();

    if (sink != nullptr) {
        for (std::size_t i = 0; i < channels_.size(); ++i) {
            sink->WriteSamples(channels_[i].Id, scratch_[i].data(), scratch_[i].size());
        }
    }
    for (auto& buffer : scratch_) buffer.clear();
}

void Model3Machine::BuildMessage(const MusicCommand& command, std::vector<std::uint8_t>& out) const {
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

void Model3Machine::SendMidiBytesForTest(const std::vector<std::uint8_t>& bytes) {
    if (midi_position_ >= midi_queue_.size()) {
        midi_queue_.clear();
        midi_position_ = 0;
    }
    for (std::uint8_t byte : bytes) midi_queue_.push_back({cycles_, byte});
}

void Model3Machine::SendCommand(const MusicCommand& command) {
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

bool Model3Machine::AcceptsCommand(const MusicCommand& command) const {
    return command.Kind != MusicCommandKind::Wsg && command.Kind != MusicCommandKind::Effect;
}
