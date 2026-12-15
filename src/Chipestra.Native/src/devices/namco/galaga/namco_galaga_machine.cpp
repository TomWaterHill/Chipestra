// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_galaga_machine.h"

#include <algorithm>
#include <charconv>
#include <string>
#include <string_view>
#include <utility>

#include "pugixml/pugixml.hpp"

namespace {
constexpr std::uint16_t kChipStart = 0x6800;
constexpr std::uint16_t kChipEnd = 0x681F;
constexpr std::uint16_t kLatchStart = 0x6820;
constexpr std::uint16_t kLatchEnd = 0x6827;
constexpr std::uint16_t kRomEnd = 0x3FFF;

// The output of the 3-voice sound generator at full volume: MAME's route level of the board (0.9 * 10 / 16) over the
// generator's mixing resolution (128 per voice, 3 voices) for the 15 * 8 steps of one voice.
constexpr float kRoutingGain = 0.5625f * 120.0f / 384.0f;
// The discrete circuit on the 54XX and 52XX outputs is routed to the mono speaker at 0.9.
constexpr float kDiscreteGain = 0.9f;
// Timing of the bytes the processors send through the 06XX, in cycles of the 3.072MHz clock: the gap between two bytes of a
// request, and between the bytes of the start-up sequence (the game sends them more slowly).
constexpr std::uint64_t kMcuByteSpacing54 = 308;
constexpr std::uint64_t kMcuByteSpacing52 = 8000;
constexpr std::uint64_t kMcuInitSpacing = 4000;
// The chip-select pulse and the delay of the data write after it (the 06XX raises the select, the processor's handler writes).
constexpr std::uint64_t kMcuSelectLength = 128;
constexpr std::uint64_t kMcuWriteDelay = 30;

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

namespace {
bool ParseMcuBytes(const pugi::xml_node& node, NamcoGalagaMachine::McuBytes& out, std::string& error) {
    std::uint32_t chip = 0;
    if (!ParseNumber(node.attribute("chip").value(), 99, chip) || (chip != 52 && chip != 54)) {
        error = "<mcu chip>: expected 52 or 54";
        return false;
    }
    out.chip = static_cast<int>(chip);
    out.bytes.clear();
    std::string_view list = node.attribute("bytes").value();
    while (!list.empty()) {
        while (!list.empty() && (list.front() == ' ' || list.front() == ',')) list.remove_prefix(1);
        if (list.empty()) break;
        std::size_t end = 0;
        while (end < list.size() && list[end] != ' ' && list[end] != ',') ++end;
        std::uint32_t value = 0;
        if (!ParseNumber(list.substr(0, end), 0xFF, value)) {
            error = "<mcu bytes>: expected bytes written as 0x..";
            return false;
        }
        out.bytes.push_back(static_cast<std::uint8_t>(value));
        list.remove_prefix(end);
    }
    if (out.bytes.empty()) {
        error = "<mcu bytes> is required";
        return false;
    }
    return true;
}
}  // namespace

bool NamcoGalagaMachine::ParseDriverConfig(const std::string& driverXml, DriverConfig& out, std::string* error, Board board) {
    const std::uint16_t kRamStart = RamStartOf(board);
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
    if (const pugi::xml_attribute base = node.attribute("ram_base")) {
        if (!ParseNumber(base.value(), static_cast<std::uint16_t>(RamEndOf(board) - 0xFF), out.ramBase) || out.ramBase < kRamStart) return fail("<driver ram_base>: expected an address inside the shared RAM");
    } else {
        return fail("<driver ram_base> is required");
    }
    for (const pugi::xml_node ram : node.children("ram")) {
        std::uint32_t address = 0;
        std::uint32_t value = 0;
        if (!ParseNumber(ram.attribute("addr").value(), RamEndOf(board), address) || address < kRamStart) return fail("<ram addr>: expected an address inside the shared RAM");
        if (!ParseNumber(ram.attribute("value").value(), 0xFF, value)) return fail("<ram value>: expected a byte");
        out.initialBytes.push_back(RamByte{static_cast<std::uint16_t>(address), static_cast<std::uint8_t>(value)});
    }
    std::string mcuError;
    for (const pugi::xml_node mcu : node.children("mcu")) {
        McuBytes bytes;
        if (!ParseMcuBytes(mcu, bytes, mcuError)) return fail(mcuError);
        out.mcuInit.push_back(std::move(bytes));
    }
    for (const pugi::xml_node request : node.children("request")) {
        Request entry;
        std::uint32_t command = 0;
        if (!ParseNumber(request.attribute("command").value(), 0xFF, command)) return fail("<request command>: expected a number 0 to 255");
        for (const Request& other : out.requests) {
            if (other.command == command) return fail("<request command>: a command is defined twice");
        }
        entry.command = static_cast<std::uint8_t>(command);
        for (const pugi::xml_node ram : request.children("ram")) {
            std::uint32_t address = 0;
            std::uint32_t value = 0;
            if (!ParseNumber(ram.attribute("addr").value(), RamEndOf(board), address) || address < kRamStart) return fail("<request><ram addr>: expected an address inside the shared RAM");
            if (!ParseNumber(ram.attribute("value").value(), 0xFF, value)) return fail("<request><ram value>: expected a byte");
            entry.ram.push_back(RamByte{static_cast<std::uint16_t>(address), static_cast<std::uint8_t>(value)});
        }
        for (const pugi::xml_node mcu : request.children("mcu")) {
            McuBytes bytes;
            if (!ParseMcuBytes(mcu, bytes, mcuError)) return fail(mcuError);
            entry.mcu.push_back(std::move(bytes));
        }
        out.requests.push_back(std::move(entry));
    }
    return true;
}

NamcoGalagaMachine::NamcoGalagaMachine(std::vector<std::uint8_t> sound_rom, std::vector<std::uint8_t> wave_rom, DriverConfig driver, Board board, McuRoms mcus)
    : sound_rom_(std::move(sound_rom)),
      wave_rom_(std::move(wave_rom)),
      driver_(std::move(driver)),
      mcu_roms_(std::move(mcus)),
      board_(board),
      ram_start_(RamStartOf(board)),
      ram_end_(RamEndOf(board)),
      cpu_clock_converter_(kNativeRuntimeTickRateHz, kCpuClockRate) {
    wave_rom_.resize(kWaveRomSize, 0);
    if (sound_rom_.size() > kRomEnd + 1u) sound_rom_.resize(kRomEnd + 1u);
}

NamcoGalagaMachine::~NamcoGalagaMachine() = default;

std::uint8_t NamcoGalagaMachine::CpuRead(std::uint16_t address) {
    if (address <= kRomEnd) return address < sound_rom_.size() ? sound_rom_[address] : 0x00;
    if (address >= ram_start_ && address <= ram_end_) return ram_[address - ram_start_];
    return 0x00;  // unmapped
}

void NamcoGalagaMachine::CpuWrite(std::uint16_t address, std::uint8_t value) {
    if (address >= ram_start_ && address <= ram_end_) {
        ram_[address - ram_start_] = value;
        return;
    }
    if (address >= kChipStart && address <= kChipEnd) {
        SyncChip(std::min<std::uint64_t>((cpu_cycles_done_ + cpu_->CyclesConsumedThisCall()) / kCpuCyclesPerChipClock, chip_block_end_samples_));
        chip_->WriteRegister(static_cast<std::uint16_t>(address - kChipStart), value);
        if (register_observer_) register_observer_(address, value);
        return;
    }
    if (address >= kLatchStart && address <= kLatchEnd) LatchWrite(address & 7u, value);
}

// An LS259 addressable latch: the low address bits pick the output, data bit 0 is the new level. Output 2 holds the sound
// CPU's NMI off while it is high.
void NamcoGalagaMachine::LatchWrite(unsigned output, std::uint8_t value) {
    if (output == 2) nmi_enabled_ = (value & 1) == 0;
    // Output 3 (low) holds the sound CPU in reset; its going high starts the CPU at its reset vector.
    if (output == 3) SetSoundCpuResetForTest((value & 1) == 0);
}

void NamcoGalagaMachine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    device_manager_.Add(std::move(cpu));
    auto chip = std::make_unique<NamcoWsgDeviceAdapter>(NamcoWsgDeviceAdapter::Type::Wsg3, wave_rom_);
    chip_ = chip.get();
    chip_->Configure(static_cast<std::uint32_t>(kChipClockRate.hz));
    device_manager_.Add(std::move(chip));

    if (!mcu_roms_.mcu54.empty()) {
        discrete_ = std::make_unique<polepos_circuits::DiscreteCircuit>(board_ == Board::Bosco ? polepos_circuits::DiscreteCircuit::Variant::Bosconian
                                                                                          : polepos_circuits::DiscreteCircuit::Variant::Galaga);
        mcu54_ = std::make_unique<Namco54xx>(mcu_roms_.mcu54, [this](int output, std::uint8_t value) {
            SyncDiscrete(mcu54_->LocalCpuCycles());
            discrete_->Write54xx(output, value);
        });
        if (!mcu_roms_.mcu52.empty()) {
            // The voice ROMs are three 4 KB chips on address lines 12 to 14 (one is selected by a low line).
            mcu52_ = std::make_unique<Namco52xx>(
                mcu_roms_.mcu52,
                [this](std::uint16_t address) -> std::uint8_t {
                    std::uint32_t offset = address;
                    if (!(offset & 0x1000)) offset = (offset & 0xFFF);
                    else if (!(offset & 0x2000)) offset = (offset & 0xFFF) | 0x1000;
                    else if (!(offset & 0x4000)) offset = (offset & 0xFFF) | 0x2000;
                    else if (!(offset & 0x8000)) offset = (offset & 0xFFF) | 0x3000;
                    return offset < mcu_roms_.voice.size() ? mcu_roms_.voice[offset] : std::uint8_t{0xFF};
                },
                [this](std::uint8_t value) {
                    SyncDiscrete(mcu52_->LocalCpuCycles());
                    discrete_->Write52xx(value);
                });
            // The serial input of the 52XX is pulled to ground on this board.
            mcu52_->SetSiLevel(0);
        }
    }

    cpu_->SetMemoryCallbacks([this](std::uint16_t addr) { return CpuRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { CpuWrite(addr, value); });
    cpu_->SetIoCallbacks([](std::uint8_t) -> std::uint8_t { return 0xFF; }, [](std::uint8_t, std::uint8_t) {});

    channels_.clear();
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel channel;
        channel.Id = v;
        channel.DeviceName = "WSG (TTL)";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = static_cast<std::uint32_t>(kChipClockRate.hz) * chip_->OutputSamplesPerClock();
        channel.RoutingGain = kRoutingGain;
        channels_.push_back(std::move(channel));
    }
    if (mcu54_) {
        for (std::uint32_t n = 0; n < 3; ++n) {
            LogicalChannel channel;
            channel.Id = chip_->VoiceCount() + n;
            channel.DeviceName = "54XX";
            channel.ChannelName = "Noise" + std::to_string(n + 1);
            channel.NativeSampleRate = polepos_circuits::DiscreteCircuit::kRate;
            channel.RoutingGain = kDiscreteGain;
            channels_.push_back(std::move(channel));
        }
    }
    if (mcu52_) {
        LogicalChannel channel;
        channel.Id = chip_->VoiceCount() + 3;
        channel.DeviceName = "52XX";
        channel.ChannelName = "Voice";
        channel.NativeSampleRate = polepos_circuits::DiscreteCircuit::kRate;
        channel.RoutingGain = kDiscreteGain;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    chip_scratch_.assign(chip_->VoiceCount(), {});

    ResetState();
    RunBootWarmup();
}

void NamcoGalagaMachine::ApplyInitialBytes() {
    for (const RamByte& byte : driver_.initialBytes) ram_[byte.address - ram_start_] = byte.value;
}

void NamcoGalagaMachine::ResetState() {
    ram_.fill(0);
    ApplyInitialBytes();
    chip_->Reset();
    cpu_->Reset();
    mcu_events_.clear();
    discrete_done_ = 0;
    mcu_cycles_done_ = 0;
    if (mcu54_) {
        discrete_->Reset();
        mcu54_->PowerOn();
        mcu54_->SetRun(true);
        if (mcu52_) {
            mcu52_->PowerOn();
            mcu52_->SetRun(true);
        }
        std::uint64_t start = 30000;
        for (const McuBytes& init : driver_.mcuInit) {
            QueueMcuBytes(init, start, kMcuInitSpacing);
            start += kMcuInitSpacing * (init.bytes.size() + 1);
        }
    }
    cumulative_ticks_ = 0;
    cpu_cycles_done_ = 0;
    chip_samples_done_ = 0;
    chip_block_end_samples_ = 0;
    next_frame_tick_ = 0;
    run_ticks_ = 0;
    next_nmi_in_frame_ = 0;
    nmi_enabled_ = false;
    cpu_held_ = false;
    command_sent_since_reset_ = false;
    repeated_address_ = -1;
    repeated_list_.clear();
    repeat_frames_ = 0;
}

void NamcoGalagaMachine::QueueMcuBytes(const McuBytes& bytes, std::uint64_t startCycle, std::uint64_t spacing) {
    auto insert = [this](const McuEvent& event) {
        auto it = mcu_events_.end();
        while (it != mcu_events_.begin() && (it - 1)->cycle > event.cycle) --it;
        mcu_events_.insert(it, event);
    };
    const std::uint64_t gap = bytes.chip == 52 ? kMcuByteSpacing52 : spacing;
    std::uint64_t t = startCycle;
    for (const std::uint8_t value : bytes.bytes) {
        insert(McuEvent{t, bytes.chip, McuEvent::Kind::SelectOn, 0});
        insert(McuEvent{t + kMcuWriteDelay, bytes.chip, McuEvent::Kind::Write, value});
        insert(McuEvent{t + kMcuSelectLength, bytes.chip, McuEvent::Kind::SelectOff, 0});
        t += gap;
    }
}

void NamcoGalagaMachine::ScheduleMcuBurstForTest(int chip, const std::vector<std::pair<std::uint64_t, std::uint8_t>>& writes) {
    auto insert = [this](const McuEvent& event) {
        auto it = mcu_events_.end();
        while (it != mcu_events_.begin() && (it - 1)->cycle > event.cycle) --it;
        mcu_events_.insert(it, event);
    };
    for (const auto& w : writes) {
        const std::uint64_t on = w.first > kMcuWriteDelay ? w.first - kMcuWriteDelay : 0;
        insert(McuEvent{on, chip, McuEvent::Kind::SelectOn, 0});
        insert(McuEvent{w.first, chip, McuEvent::Kind::Write, w.second});
        insert(McuEvent{on + kMcuSelectLength, chip, McuEvent::Kind::SelectOff, 0});
    }
}

const NamcoGalagaMachine::Request* NamcoGalagaMachine::FindRequest(std::uint8_t command) const {
    for (const Request& request : driver_.requests) {
        if (request.command == command) return &request;
    }
    return nullptr;
}

// The 52XX writes its output DAC at an audio rate, so both chips advance together in steps of one discrete sample and
// their writes reach the analogue circuit in time order.
void NamcoGalagaMachine::RunMcuPairTo(std::uint64_t cycles) {
    if (!mcu52_) {
        mcu54_->RunTo(cycles);
        return;
    }
    std::uint64_t at = std::min(mcu54_->LocalCpuCycles(), mcu52_->LocalCpuCycles());
    while (at < cycles) {
        at = std::min<std::uint64_t>(cycles, (at / 64 + 1) * 64);
        mcu54_->RunTo(at);
        mcu52_->RunTo(at);
    }
}

void NamcoGalagaMachine::RunMcusTo(std::uint64_t cycles) {
    if (!mcu54_) return;
    while (!mcu_events_.empty() && mcu_events_.front().cycle <= cycles) {
        const McuEvent event = mcu_events_.front();
        mcu_events_.pop_front();
        RunMcuPairTo(event.cycle);
        if (event.chip == 52 && mcu52_) {
            if (event.kind == McuEvent::Kind::SelectOn) mcu52_->ChipSelect(true);
            else if (event.kind == McuEvent::Kind::SelectOff) mcu52_->ChipSelect(false);
            else mcu52_->Write(event.value);
        } else if (event.chip == 54) {
            if (event.kind == McuEvent::Kind::SelectOn) mcu54_->ChipSelect(true);
            else if (event.kind == McuEvent::Kind::SelectOff) mcu54_->ChipSelect(false);
            else mcu54_->Write(event.value);
        }
    }
    RunMcuPairTo(cycles);
    mcu_cycles_done_ = std::max(mcu_cycles_done_, cycles);
}

void NamcoGalagaMachine::SyncDiscrete(std::uint64_t cycles) {
    if (!discrete_) return;
    const std::uint64_t samples = cycles / 64;
    std::array<float, 4> out{};
    while (discrete_done_ < samples) {
        discrete_->Step(out);
        for (int n = 0; n < 4; ++n) discrete_scratch_[n].push_back(out[n]);
        ++discrete_done_;
    }
}

void NamcoGalagaMachine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoGalagaMachine::Shutdown() {}

std::vector<LogicalChannel>& NamcoGalagaMachine::LogicalChannels() { return channels_; }

void NamcoGalagaMachine::SyncChip(std::uint64_t samples) {
    if (samples <= chip_samples_done_) return;
    chip_->Render(samples - chip_samples_done_, chip_scratch_);
    chip_samples_done_ = samples;
}

void NamcoGalagaMachine::SetSoundCpuResetForTest(bool held) {
    if (held == cpu_held_) return;
    cpu_held_ = held;
    if (!held) cpu_->ResetLine();
}

void NamcoGalagaMachine::RunCpuTo(std::uint64_t targetCycles) {
    if (cpu_held_) {
        cpu_cycles_done_ = std::max(cpu_cycles_done_, targetCycles);
        return;
    }
    while (cpu_cycles_done_ < targetCycles) {
        const std::uint64_t used = cpu_->Execute(targetCycles - cpu_cycles_done_);
        cpu_cycles_done_ += used;
        if (used == 0) break;
    }
}

// Runs the sound CPU to `endTick`, delivering the two NMIs of every frame at their scanlines on the way.
void NamcoGalagaMachine::RunBlock(std::uint64_t endTick) {
    for (;;) {
        const std::int64_t nmiTick = static_cast<std::int64_t>(next_frame_tick_ + (next_nmi_in_frame_ == 0 ? kFirstNmiTick : kSecondNmiTick)) - static_cast<std::int64_t>(phase_ticks_);
        if (nmiTick > static_cast<std::int64_t>(endTick)) break;
        const bool inPast = nmiTick < static_cast<std::int64_t>(run_ticks_);
        if (!inPast) {
            RunCpuTo(cpu_clock_converter_.TicksToCycles(EmuDuration(static_cast<std::uint64_t>(nmiTick))));
            if (nmi_enabled_ && !cpu_held_) {
                cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Assert);
                cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Clear);
            }
        }
        if (next_nmi_in_frame_ == 0) {
            next_nmi_in_frame_ = 1;
        } else {
            next_nmi_in_frame_ = 0;
            next_frame_tick_ += kFrameTicks;
            if (repeated_address_ >= 0) ram_[repeated_address_ - ram_start_] = repeated_value_;
            for (const RamByte& byte : repeated_list_) ram_[byte.address - ram_start_] = byte.value;
        }
    }
    const std::uint64_t endCycles = cpu_clock_converter_.TicksToCycles(EmuDuration(endTick));
    RunCpuTo(endCycles);
    RunMcusTo(endCycles);
    SyncDiscrete(endCycles);
    run_ticks_ = endTick;
    // The sound program asks the main CPU to acknowledge its ROM check by leaving a value in a flag byte (0xFF at 0x8A01 for
    // Dig Dug, the check result at 0x8C01 for Bosconian) and waits for it to become 0.
    if (handshake_ && board_ != Board::Xevious) {
        const std::uint16_t flag = board_ == Board::Bosco ? 0x8C01 : 0x8A01;
        std::uint8_t& value = ram_[flag - ram_start_];
        if (board_ == Board::Bosco ? value != 0 : value == 0xFF) value = 0;
    }
}

void NamcoGalagaMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : chip_scratch_) buffer.clear();
    for (std::vector<float>& buffer : discrete_scratch_) buffer.clear();

    cumulative_ticks_ += duration.ticks;
    chip_block_end_samples_ = cumulative_ticks_ * kChipClockRate.hz / kNativeRuntimeTickRateHz;
    RunBlock(cumulative_ticks_);
    SyncChip(chip_block_end_samples_);

    if (sink != nullptr) {
        for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
            sink->WriteSamples(channels_[v].Id, chip_scratch_[v].data(), chip_scratch_[v].size());
        }
        if (discrete_) {
            const std::uint32_t first = chip_->VoiceCount();
            const std::uint32_t count = mcu52_ ? 4u : 3u;
            for (std::uint32_t n = 0; n < count; ++n) {
                sink->WriteSamples(channels_[first + n].Id, discrete_scratch_[n].data(), discrete_scratch_[n].size());
            }
        }
    }
    UpdateChannelRouting();
}

void NamcoGalagaMachine::UpdateChannelRouting() {
    // The chip drives one mono speaker: a voice sits in the centre at volume / 15 of the full level.
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel& channel = channels_[v];
        channel.RoutingGain = kRoutingGain * (static_cast<float>(chip_->VoiceVolume(v)) / 15.0f);
        if (!channel.PanOverridden) channel.Pan = 0.0f;
    }
}

void NamcoGalagaMachine::RunBootWarmup() {
    for (std::uint64_t rendered = 0; rendered < kBootWarmupFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
}

void NamcoGalagaMachine::SendCommand(const MusicCommand& command) {
    // A control track (the Music Stop) makes no request: the sound program has no "silence everything" request, so the
    // Machine goes back to the state after its start-up run, which is silent.
    if ((command.Auxiliary & kControlTrackBit) != 0) {
        if (command_sent_since_reset_) Reset();
        return;
    }
    // The sound program has no "silence everything" request: start from the power-on state once something was requested.
    if (command_sent_since_reset_) Reset();
    if (const Request* request = FindRequest(command.Value)) {
        const bool repeat = (command.Auxiliary & kRepeatRequestBit) != 0;
        for (const RamByte& byte : request->ram) {
            ram_[byte.address - ram_start_] = byte.value;
            if (repeat) repeated_list_.push_back(byte);
        }
        std::uint64_t start = cpu_cycles_done_ + 256;
        for (const McuBytes& bytes : request->mcu) {
            if ((bytes.chip == 54 && mcu54_) || (bytes.chip == 52 && mcu52_)) QueueMcuBytes(bytes, start, kMcuByteSpacing54);
        }
        command_sent_since_reset_ = true;
        return;
    }
    const std::uint32_t address = driver_.ramBase + command.Value;
    const std::uint8_t number = (command.Auxiliary & 0x0F) != 0 ? (command.Auxiliary & 0x0F) : 1;
    if (address >= ram_start_ && address <= ram_end_) ram_[address - ram_start_] = number;
    repeated_address_ = (command.Auxiliary & kRepeatRequestBit) != 0 && address <= ram_end_ ? static_cast<int>(address) : -1;
    repeated_value_ = number;
    command_sent_since_reset_ = true;
}

bool NamcoGalagaMachine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    return command.Kind != MusicCommandKind::Effect && (FindRequest(command.Value) != nullptr || driver_.ramBase + command.Value <= ram_end_);
}

void NamcoGalagaMachine::OnPanOverrideCleared(std::uint32_t) {}
