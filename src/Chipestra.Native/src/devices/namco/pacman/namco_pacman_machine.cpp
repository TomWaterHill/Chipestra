// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_pacman_machine.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>

#include "pugixml/pugixml.hpp"

namespace {
constexpr std::size_t kProgramSize = 0x4000;
constexpr std::uint16_t kPacmanRamEnd = 0x4FFF;

// The output of the 3-voice sound generator at full volume: the board's route level (1.0) over the generator's mixing
// resolution (128 per voice, 3 voices) for the 15 * 8 steps of one voice.
constexpr float kRoutingGain = 1.0f * 120.0f / 384.0f;
// Rally-X: the sound reaches the speaker through the bridged power amplifier. Gain: the 4.7k/1k divider seen through R28 (10k)
// is 0.0762, times the mix input's 3.2 and the amplifier's 2 x 29, times the output's 0.1 = 1.414. The low-pass is R28 || R30 || VR1
// = 762 ohm with C28 = 47 nF: 4.44 kHz.
constexpr float kRallyxAmplifierGain = 3.2f * (825.0f / 10825.0f) * 58.0f * 0.1f;
constexpr double kRallyxLowPassHz = 1.0 / (6.283185307179586 * 762.0 * 47e-9);

// Input ports with nothing pressed (active low), the default dip switches of the boards.
constexpr std::uint8_t kPacmanIn0 = 0xFF;
constexpr std::uint8_t kPacmanIn1 = 0xFF;
constexpr std::uint8_t kPacmanDsw1 = 0xC9;
constexpr std::uint8_t kPacmanDsw2 = 0x00;
constexpr std::uint8_t kRallyxP1 = 0xFF;
constexpr std::uint8_t kRallyxP2 = 0xFF;
constexpr std::uint8_t kRallyxDsw = 0xCA;

bool ParseNumber(std::string_view text, std::uint32_t maxValue, std::uint32_t& out) {
    int base = 10;
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        text.remove_prefix(2);
    }
    std::uint32_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value, base);
    if (text.empty() || result.ec != std::errc() || result.ptr != text.data() + text.size() || value > maxValue) return false;
    out = value;
    return true;
}
}  // namespace

bool NamcoPacmanMachine::ParseDriverConfig(const std::string& driverXml, DriverConfig& out, std::string* error) {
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
    if (const pugi::xml_attribute layout = node.attribute("layout")) {
        const std::string_view value = layout.value();
        if (value == "split") out.splitLayout = true;
        else if (value != "sequential") return fail("<driver layout>: expected \"sequential\" or \"split\"");
    }
    if (const pugi::xml_attribute warmup = node.attribute("warmup_ms")) {
        if (!ParseNumber(warmup.value(), 60000, out.warmupMs)) return fail("<driver warmup_ms>: expected a number of milliseconds (0 to 60000)");
    }
    auto parseRam = [&](const pugi::xml_node ram, RamByte& byte, std::string& message) {
        std::uint32_t address = 0;
        std::uint32_t value = 0;
        if (!ParseNumber(ram.attribute("addr").value(), 0xFFFF, address)) { message = "<ram addr>: expected an address"; return false; }
        if (!ParseNumber(ram.attribute("value").value(), 0xFF, value)) { message = "<ram value>: expected a byte"; return false; }
        byte.address = static_cast<std::uint16_t>(address);
        byte.value = static_cast<std::uint8_t>(value);
        return true;
    };
    for (const pugi::xml_node ram : node.children("ram")) {
        RamByte byte;
        std::string message;
        if (!parseRam(ram, byte, message)) return fail(message);
        out.initialBytes.push_back(byte);
    }
    for (const pugi::xml_node request : node.children("request")) {
        Request r;
        if (!ParseNumber(request.attribute("command").value(), 0xFF, r.command)) return fail("<request command>: expected a number 0 to 255");
        for (const pugi::xml_node ram : request.children("ram")) {
            RamByte byte;
            std::string message;
            if (!parseRam(ram, byte, message)) return fail(message);
            r.bytes.push_back(byte);
        }
        if (r.bytes.empty()) return fail("<request>: at least one <ram> is required");
        if (const pugi::xml_attribute hold = request.attribute("hold_frames")) {
            if (!ParseNumber(hold.value(), 1000000, r.holdFrames) || r.holdFrames == 0) return fail("<request hold_frames>: expected a number of frames (1 to 1000000)");
        }
        for (const Request& other : out.requests) {
            if (other.command == r.command) return fail("<request command>: a number is used twice");
        }
        out.requests.push_back(std::move(r));
    }
    return true;
}

std::vector<std::uint8_t> NamcoPacmanMachine::LayOutProgram(const std::vector<std::vector<std::uint8_t>>& files, bool splitLayout) {
    std::vector<std::uint8_t> image(kProgramSize, 0);
    if (!splitLayout) {
        std::size_t at = 0;
        for (const auto& file : files) {
            for (std::size_t i = 0; i < file.size() && at + i < image.size(); ++i) image[at + i] = file[i];
            at += file.size();
        }
        return image;
    }
    for (std::size_t index = 0; index < files.size(); ++index) {
        const auto& file = files[index];
        for (std::size_t i = 0; i < file.size(); ++i) {
            const std::size_t half = i / 0x800;
            // Each 4 KB file holds two 2 KB halves: the first at (pair * 0x2000 + slot * 0x800), the second 0x1000 above it.
            const std::size_t dest = (index / 2) * 0x2000 + half * 0x1000 + (index % 2) * 0x800 + i % 0x800;
            if (dest < image.size()) image[dest] = file[i];
        }
    }
    return image;
}

NamcoPacmanMachine::NamcoPacmanMachine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> wave_rom, DriverConfig driver, Board board)
    : program_(std::move(program)),
      wave_rom_(std::move(wave_rom)),
      driver_(std::move(driver)),
      board_(board),
      // Pac-Man's picture is 224 lines of 264, Rally-X's 240: the vertical blank starts after the picture.
      vblank_tick_(static_cast<std::uint16_t>(kFrameTicks * (board == Board::Pacman ? 224 : 240) / 264)),
      cpu_clock_converter_(kNativeRuntimeTickRateHz, kCpuClockRate) {
    wave_rom_.resize(NamcoWsgDeviceAdapter::kWaveRomSize, 0);
    program_.resize(kProgramSize, 0);
}

NamcoPacmanMachine::~NamcoPacmanMachine() = default;

std::uint8_t NamcoPacmanMachine::CpuRead(std::uint16_t address) {
    if (board_ == Board::Pacman) {
        const std::uint16_t a = address & 0x7FFF;
        if (a < 0x4000) return program_[a];
        const std::uint16_t b = a & 0x5FFF;
        if (b <= kPacmanRamEnd) {
            if (b >= 0x4800 && b < 0x4C00) return 0xBF;  // unmapped
            return ram_[b - 0x4000];
        }
        switch (b & 0x00C0) {
            case 0x00: return kPacmanIn0;
            case 0x40: return kPacmanIn1;
            case 0x80: return kPacmanDsw1;
            default: return kPacmanDsw2;
        }
    }
    if (address < 0x4000) return program_[address];
    if (address >= 0x8000 && address <= 0x8FFF) return ram_[address - 0x8000];
    if (address >= 0x9800 && address <= 0x9FFF) return ram_[address - 0x9800 + 0x1000];
    if (address == 0xA000) return kRallyxP1;
    if (address == 0xA080) return kRallyxP2;
    if (address == 0xA100) return kRallyxDsw;
    return 0xFF;
}

void NamcoPacmanMachine::CpuWrite(std::uint16_t address, std::uint8_t value) {
    if (board_ == Board::Pacman) {
        const std::uint16_t a = address & 0x7FFF;
        if (a < 0x4000) return;
        const std::uint16_t b = a & 0x5FFF;
        if (b <= kPacmanRamEnd) {
            if (b >= 0x4800 && b < 0x4C00) return;
            ram_[b - 0x4000] = value;
            return;
        }
        const std::uint16_t reg = b & 0x50FF;
        if ((reg & 0xC0) == 0x00) {
            LatchWrite(reg & 7u, value);
        } else if ((reg & 0xE0) == 0x40) {
            SyncChip(std::min<std::uint64_t>((cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / kCpuCyclesPerChipClock, chip_block_end_samples_));
            chip_->WriteRegister(static_cast<std::uint16_t>(reg & 0x1F), value);
            if (register_observer_) register_observer_(static_cast<std::uint16_t>(reg & 0x1F), value);
        }
        return;
    }
    if (address >= 0x8000 && address <= 0x8FFF) {
        ram_[address - 0x8000] = value;
    } else if (address >= 0x9800 && address <= 0x9FFF) {
        ram_[address - 0x9800 + 0x1000] = value;
    } else if (address >= 0xA100 && address <= 0xA11F) {
        SyncChip(std::min<std::uint64_t>((cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / kCpuCyclesPerChipClock, chip_block_end_samples_));
        chip_->WriteRegister(static_cast<std::uint16_t>(address - 0xA100), value);
        if (register_observer_) register_observer_(static_cast<std::uint16_t>(address - 0xA100), value);
    } else if (address >= 0xA180 && address <= 0xA187) {
        LatchWrite(address & 7u, value);
    }
}

// The board's addressable latch: the low address bits pick the output, data bit 0 is the new level.
void NamcoPacmanMachine::LatchWrite(unsigned output, std::uint8_t value) {
    const bool level = (value & 1) != 0;
    const unsigned irqOutput = board_ == Board::Pacman ? 0 : 1;
    if (output == irqOutput) {
        irq_enabled_ = level;
        if (!level) cpu_->SetInputLine(Z80InputLine::Irq, Z80InputLineState::Clear);
    } else if ((board_ == Board::Pacman && output == 1) || (board_ == Board::Rallyx && output == 2)) {
        chip_->SetSoundEnable(level);
    }
}

void NamcoPacmanMachine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    auto chip = std::make_unique<NamcoWsgDeviceAdapter>(NamcoWsgDeviceAdapter::Type::Wsg3, wave_rom_);
    chip_ = chip.get();
    chip_->Configure(static_cast<std::uint32_t>(kChipClockRate.hz));
    device_manager_.Add(std::move(chip));

    cpu_->SetMemoryCallbacks([this](std::uint16_t addr) { return CpuRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { CpuWrite(addr, value); });
    cpu_->SetIoCallbacks([](std::uint8_t) -> std::uint8_t { return 0xFF; },
                         [this](std::uint8_t port, std::uint8_t value) {
                             if (port == 0) irq_vector_ = value;
                         });
    cpu_->SetInterruptAcknowledgeCallback([this]() -> std::uint32_t { return irq_vector_; });

    channels_.clear();
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel channel;
        channel.Id = v;
        channel.DeviceName = "WSG (TTL)";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kChipClockRate.hz) * chip_->OutputSamplesPerClock();
        channel.RoutingGain = kRoutingGain * (board_ == Board::Rallyx ? kRallyxAmplifierGain : 1.0f);
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    chip_scratch_.assign(chip_->VoiceCount(), {});

    PowerOn();
    RunBootWarmup();
    CaptureSnapshot();
}

void NamcoPacmanMachine::PowerOn() {
    ram_.fill(0);
    chip_->Reset();
    cpu_->Reset();
    cumulative_ticks_ = 0;
    cpu_cycles_done_ = 0;
    chip_samples_done_ = 0;
    chip_block_end_samples_ = 0;
    next_frame_tick_ = 0;
    run_ticks_ = 0;
    irq_enabled_ = false;
    irq_vector_ = 0;
    repeated_.clear();
    hold_frames_left_ = 0;
    hold_end_.clear();
    command_sent_since_reset_ = false;
}

void NamcoPacmanMachine::CaptureSnapshot() {
    snapshot_.cpu = cpu_->SaveState();
    snapshot_.ram = ram_;
    snapshot_.cumulative_ticks = cumulative_ticks_;
    snapshot_.cpu_cycles_done = cpu_cycles_done_;
    snapshot_.chip_samples_done = chip_samples_done_;
    snapshot_.chip_block_end_samples = chip_block_end_samples_;
    snapshot_.next_frame_tick = next_frame_tick_;
    snapshot_.run_ticks = run_ticks_;
    snapshot_.irq_enabled = irq_enabled_;
    snapshot_.irq_vector = irq_vector_;
    snapshot_.valid = true;
}

void NamcoPacmanMachine::RestoreSnapshot() {
    if (!snapshot_.valid) {
        PowerOn();
        return;
    }
    cpu_->RestoreState(snapshot_.cpu);
    ram_ = snapshot_.ram;
    cumulative_ticks_ = snapshot_.cumulative_ticks;
    cpu_cycles_done_ = snapshot_.cpu_cycles_done;
    chip_samples_done_ = snapshot_.chip_samples_done;
    chip_block_end_samples_ = snapshot_.chip_block_end_samples;
    next_frame_tick_ = snapshot_.next_frame_tick;
    run_ticks_ = snapshot_.run_ticks;
    irq_enabled_ = snapshot_.irq_enabled;
    irq_vector_ = snapshot_.irq_vector;
    // The generator's registers are written again by the game's program at every frame.
    chip_->Reset();
    chip_->SetSoundEnable(true);
    repeated_.clear();
    hold_frames_left_ = 0;
    hold_end_.clear();
    command_sent_since_reset_ = false;
}

void NamcoPacmanMachine::Reset() {
    RestoreSnapshot();
    output_filter_state_.fill(0.0f);
    channels_registered_ = false;
}

void NamcoPacmanMachine::Shutdown() {}

std::vector<LogicalChannel>& NamcoPacmanMachine::LogicalChannels() { return channels_; }

void NamcoPacmanMachine::SyncChip(std::uint64_t samples) {
    if (samples <= chip_samples_done_) return;
    chip_->Render(samples - chip_samples_done_, chip_scratch_);
    chip_samples_done_ = samples;
}

void NamcoPacmanMachine::RunCpuTo(std::uint64_t targetCycles) {
    while (cpu_cycles_done_ < targetCycles) {
        const std::uint64_t used = cpu_->Execute(targetCycles - cpu_cycles_done_);
        cpu_cycles_done_ += used;
        if (used == 0) break;
    }
}

// Runs the CPU to `endTick`, raising the vertical blank interrupt of every frame at its tick on the way.
void NamcoPacmanMachine::RunBlock(std::uint64_t endTick) {
    for (;;) {
        const std::uint64_t irqTick = next_frame_tick_ + vblank_tick_;
        if (irqTick > endTick) break;
        RunCpuTo(cpu_clock_converter_.TicksToCycles(EmuDuration(irqTick)));
        if (irq_enabled_) cpu_->AssertIrqHoldLine();
        next_frame_tick_ += kFrameTicks;
        for (const auto& [index, value] : repeated_) ram_[static_cast<std::size_t>(index)] = value;
        if (hold_frames_left_ > 0 && --hold_frames_left_ == 0) {
            // The game's program clears the request at the end of the scene or entry.
            for (const auto& [index, value] : hold_end_) ram_[static_cast<std::size_t>(index)] = value;
            repeated_.clear();
        }
    }
    RunCpuTo(cpu_clock_converter_.TicksToCycles(EmuDuration(endTick)));
    run_ticks_ = endTick;
}

void NamcoPacmanMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : chip_scratch_) buffer.clear();

    cumulative_ticks_ += duration.ticks;
    chip_block_end_samples_ = cumulative_ticks_ * kChipClockRate.hz / kNativeRuntimeTickRateHz;
    RunBlock(cumulative_ticks_);
    SyncChip(chip_block_end_samples_);

    if (board_ == Board::Rallyx) {
        // The scratch buffers hold the channels' native rate (clock x OutputSamplesPerClock), not the chip clock rate.
        const float alpha = static_cast<float>(1.0 - std::exp(-6.283185307179586 * kRallyxLowPassHz / static_cast<double>(kChipClockRate.hz * chip_->OutputSamplesPerClock())));
        for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
            float state = output_filter_state_[v];
            for (float& sample : chip_scratch_[v]) {
                state += alpha * (sample - state);
                sample = state;
            }
            output_filter_state_[v] = state;
        }
    }
    if (sink != nullptr) {
        for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
            sink->WriteSamples(channels_[v].Id, chip_scratch_[v].data(), chip_scratch_[v].size());
        }
    }
    UpdateChannelRouting();
}

void NamcoPacmanMachine::UpdateChannelRouting() {
    // The chip drives one mono speaker: a voice sits in the centre at volume / 15 of the full level.
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel& channel = channels_[v];
        channel.RoutingGain = kRoutingGain * (board_ == Board::Rallyx ? kRallyxAmplifierGain : 1.0f) * (static_cast<float>(chip_->VoiceVolume(v)) / 15.0f);
        if (!channel.PanOverridden) channel.Pan = 0.0f;
    }
}

void NamcoPacmanMachine::RunBootWarmup() {
    // The bytes of <driver><ram> are written one second before the end of the run, so that the program has gone through
    // the state they set before the first request.
    const std::uint64_t total = static_cast<std::uint64_t>(driver_.warmupMs) * kNativeRuntimeTickRateHz / 1000;
    const std::uint64_t beforeBytes = total > kNativeRuntimeTickRateHz ? total - kNativeRuntimeTickRateHz : 0;
    std::uint64_t rendered = 0;
    for (; rendered < beforeBytes; rendered += kBlockFrames) Render(EmuDuration{kBlockFrames}, nullptr);
    for (const RamByte& byte : driver_.initialBytes) CpuWrite(byte.address, byte.value);
    for (; rendered < total; rendered += kBlockFrames) Render(EmuDuration{kBlockFrames}, nullptr);
    output_filter_state_.fill(0.0f);
}

void NamcoPacmanMachine::SendCommand(const MusicCommand& command) {
    // A control track (the Music Stop) makes no request: the sound program has no "silence everything" request, so the
    // Machine goes back to the state after its start-up run, which is silent.
    if ((command.Auxiliary & kControlTrackBit) != 0) {
        if (command_sent_since_reset_) Reset();
        return;
    }
    // The game's sound routine has no "silence everything" request: start from the state after the start-up run.
    if (command_sent_since_reset_) Reset();
    const Request* request = nullptr;
    for (const Request& r : driver_.requests) {
        if (r.command == command.Value) request = &r;
    }
    if (request == nullptr) return;
    repeated_.clear();
    hold_frames_left_ = request->holdFrames;
    hold_end_.clear();
    for (const RamByte& byte : request->bytes) {
        CpuWrite(byte.address, byte.value);
        if ((command.Auxiliary & kRepeatRequestBit) != 0 || request->holdFrames > 0) {
            // The byte lives in the board's RAM: find its index the way CpuWrite does.
            int index = 0;
            if (board_ == Board::Pacman) index = (byte.address & 0x5FFF) - 0x4000;
            else index = byte.address >= 0x9800 ? (byte.address - 0x9800 + 0x1000) : (byte.address - 0x8000);
            if ((command.Auxiliary & kRepeatRequestBit) != 0) repeated_.emplace_back(index, byte.value);
            if (request->holdFrames > 0) {
                // When the request is cleared a byte goes back to the value the start-up gives it (0 if it has none).
                std::uint8_t back = 0;
                for (const RamByte& initial : driver_.initialBytes) {
                    if (initial.address == byte.address) back = initial.value;
                }
                hold_end_.emplace_back(index, back);
            }
        }
    }
    command_sent_since_reset_ = true;
}

bool NamcoPacmanMachine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    if (command.Kind == MusicCommandKind::Effect) return false;
    for (const Request& r : driver_.requests) {
        if (r.command == command.Value) return true;
    }
    return false;
}

void NamcoPacmanMachine::OnPanOverrideCleared(std::uint32_t) {}
