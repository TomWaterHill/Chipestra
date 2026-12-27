// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "z80_ym2610_machine.h"

#include "pugixml/pugixml.hpp"

#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

namespace {
// Time the sound program gets after a reset to set itself up before the first command (0.256 s).
constexpr std::uint64_t kBootFrames = 256ull * 192;
// Time between two boot commands (0.096 s).
constexpr std::uint64_t kBootCommandFrames = 96ull * 192;
}  // namespace

Z80Ym2610Machine::Z80Ym2610Machine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> adpcmARom,
                                   std::vector<std::uint8_t> adpcmBRom, const Board& board)
    : program_(std::move(program)),
      adpcmARom_(std::move(adpcmARom)),
      adpcmBRom_(std::move(adpcmBRom)),
      board_(board),
      clockConverter_(kNativeRuntimeTickRateHz, ClockRate{board.z80Hz}) {}

Z80Ym2610Machine::~Z80Ym2610Machine() = default;

bool Z80Ym2610Machine::ParseBootCommands(const std::string& driverXml, std::vector<std::uint8_t>& out,
                                         std::string* error) {
    out.clear();
    const auto fail = [&](const std::string& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    pugi::xml_document doc;
    const pugi::xml_parse_result parsed =
        doc.load_buffer(driverXml.data(), driverXml.size(), pugi::parse_default, pugi::encoding_utf8);
    if (!parsed) return fail(std::string("<driver>: ") + parsed.description());
    const char* text = doc.child("driver").attribute("boot_commands").value();
    while (*text != 0) {
        if (*text == ' ') {
            ++text;
            continue;
        }
        char* end = nullptr;
        const unsigned long value = std::strtoul(text, &end, 0);
        if (end == text || (*end != 0 && *end != ' ') || value == 0 || value > 0xFF || out.size() == 8) {
            return fail("<driver boot_commands>: expected up to 8 commands (0x01-0xFF) separated by spaces");
        }
        out.push_back(static_cast<std::uint8_t>(value));
        text = end;
    }
    return true;
}

void Z80Ym2610Machine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    deviceManager_.Add(std::move(cpu));

    auto ym = std::make_unique<Ym2610DeviceAdapter>(
        std::move(adpcmARom_), std::move(adpcmBRom_), [this](bool asserted) {
            cpu_->SetInputLine(Z80InputLine::Irq, asserted ? Z80InputLineState::Assert : Z80InputLineState::Clear);
        });
    ym_ = ym.get();
    deviceManager_.Add(std::move(ym));

    cpu_->SetMemoryCallbacks([this](std::uint16_t a) { return ReadMemory(a); },
                             [this](std::uint16_t a, std::uint8_t v) { WriteMemory(a, v); });
    cpu_->SetIoCallbacks([this](std::uint8_t p) { return ReadPort(p); },
                         [this](std::uint8_t p, std::uint8_t v) { WritePort(p, v); });

    channels_.clear();
    const auto add = [this](std::uint32_t id, const std::string& name, std::uint32_t rate) {
        LogicalChannel channel;
        channel.Id = id;
        channel.DeviceName = "YM2610";
        channel.ChannelName = name;
        channel.NativeSampleRate = rate;
        channel.RoutingGain = 1.0f;
        channels_.push_back(std::move(channel));
    };
    for (std::uint32_t ch = 0; ch < Ym2610DeviceAdapter::kFmChannelCount; ++ch) {
        add(Ym2610DeviceAdapter::kFmBase + ch, "FM " + std::to_string(ch + 1),
            Ym2610DeviceAdapter::kFmAdpcmOutputSampleRateHz);
    }
    for (std::uint32_t ch = 0; ch < Ym2610DeviceAdapter::kSsgChannelCount; ++ch) {
        add(Ym2610DeviceAdapter::kSsgBase + ch, "SSG " + std::to_string(ch + 1),
            Ym2610DeviceAdapter::kSsgOutputSampleRateHz);
    }
    for (std::uint32_t ch = 0; ch < Ym2610DeviceAdapter::kAdpcmAChannelCount; ++ch) {
        add(Ym2610DeviceAdapter::kAdpcmABase + ch, "ADPCM-A " + std::to_string(ch + 1),
            Ym2610DeviceAdapter::kFmAdpcmOutputSampleRateHz);
    }
    add(Ym2610DeviceAdapter::kAdpcmBBase, "ADPCM-B", Ym2610DeviceAdapter::kFmAdpcmOutputSampleRateHz);
    channelsRegistered_ = false;
    scratch_.assign(kChannelCount, {});

    ResetBoard();
}

void Z80Ym2610Machine::Reset() { ResetBoard(); }

void Z80Ym2610Machine::ResetBoard() {
    cpu_->Reset();
    cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Clear);
    cpu_->SetInputLine(Z80InputLine::Irq, Z80InputLineState::Clear);
    ym_->Reset();
    ram_.fill(0);
    latch_ = 0;
    latchPending_ = false;
    nmiEnabled_ = false;
    if (board_.map == Map::NeoGeo) {
        // The banks of a board without banking: the windows continue the fixed region.
        bank_[0] = 0x1e;
        bank_[1] = 0x0e;
        bank_[2] = 0x06;
        bank_[3] = 0x02;
    } else {
        bank_[0] = bank_[1] = bank_[2] = bank_[3] = 0;
    }
    commandSent_ = false;
    for (DcBlocker& blocker : ssgDc_) blocker = DcBlocker{};
    channelsRegistered_ = false;
    soundSyncCursor_ = 0;
    ticks_ = 0;
    cycles_ = 0;
    UpdateRouting();
    RunSilently(kBootFrames);
    if (board_.map == Map::Psikyo) {
        // The sound program plays a sample of about one second when it is powered on, longer than the boot above.
        // Stop all ADPCM-A voices so that its end does not sound over the start of the song.
        ym_->Write(2, 0x00);
        ym_->Write(3, 0xBF);
    }
    // The commands the board's main program sends before it asks for any music.
    for (const std::uint8_t command : board_.bootCommands) {
        Latch(command);
        RunSilently(kBootCommandFrames);
    }
}

void Z80Ym2610Machine::Latch(std::uint8_t value) {
    latch_ = value;
    latchPending_ = true;
    UpdateNmi();
}

void Z80Ym2610Machine::Shutdown() {}

std::vector<LogicalChannel>& Z80Ym2610Machine::LogicalChannels() { return channels_; }

void Z80Ym2610Machine::RunSilently(std::uint64_t frames) {
    for (std::uint64_t rendered = 0; rendered < frames; rendered += 256) Render(EmuDuration{256}, nullptr);
}

std::uint8_t Z80Ym2610Machine::ProgramByte(std::size_t offset) const {
    return offset < program_.size() ? program_[offset] : 0xFF;
}

std::uint8_t Z80Ym2610Machine::ReadMemory(std::uint16_t address) const {
    switch (board_.map) {
        case Map::NeoGeo: {
            if (address < 0x8000) return ProgramByte(address);
            if (address >= 0xF800) return ram_[address - 0xF800];
            // Window n (0 = F000 ... 3 = 8000) has banks of 2 KB << n. The addresses wrap at the size of the program.
            const int window = address >= 0xF000 ? 0 : address >= 0xE000 ? 1 : address >= 0xC000 ? 2 : 3;
            const std::size_t size = std::size_t{0x800} << window;
            const std::size_t offset = (static_cast<std::size_t>(bank_[window]) * size) + (address & (size - 1));
            return program_.empty() ? 0xFF : program_[offset % program_.size()];
        }
        case Map::Psikyo:
            if (address < 0x8000) return ProgramByte(address);
            if (address < 0x8200) return ram_[address - 0x8000];
            // The window starts at 0x8200 and shows the bank from its offset 0x200.
            return ProgramByte(std::size_t{bank_[0]} * 0x8000 + (address - 0x8000));
        case Map::VideoSystem:
            if (address < 0x7800) return ProgramByte(address);
            if (address < 0x8000) return ram_[address - 0x7800];
            return ProgramByte(std::size_t{bank_[0]} * 0x8000 + (address - 0x8000));
    }
    return 0xFF;
}

void Z80Ym2610Machine::WriteMemory(std::uint16_t address, std::uint8_t value) {
    switch (board_.map) {
        case Map::NeoGeo:
            if (address >= 0xF800) ram_[address - 0xF800] = value;
            break;
        case Map::Psikyo:
            if (address >= 0x8000 && address < 0x8200) ram_[address - 0x8000] = value;
            break;
        case Map::VideoSystem:
            if (address >= 0x7800 && address < 0x8000) ram_[address - 0x7800] = value;
            break;
    }
}

std::uint8_t Z80Ym2610Machine::ReadYm(std::uint8_t offset) {
    SyncSoundDevices(cpu_->CyclesConsumedThisCall());
    return ym_->Read(offset);
}

void Z80Ym2610Machine::WriteYm(std::uint8_t offset, std::uint8_t value) {
    SyncSoundDevices(cpu_->CyclesConsumedThisCall());
    ym_->Write(offset, value);
    if (ymWriteObserver_) ymWriteObserver_(cycles_ + cpu_->CyclesConsumedThisCall(), offset, value);
    UpdateRouting(true);
}

std::uint8_t Z80Ym2610Machine::ReadPort(std::uint8_t port) {
    switch (board_.map) {
        case Map::NeoGeo:
            if (port == 0x00) {
                latchPending_ = false;
                UpdateNmi();
                return latch_;
            }
            if (port >= 0x04 && port <= 0x07) return ReadYm(static_cast<std::uint8_t>(port - 0x04));
            // Reading 08-0B sets a bank; the upper byte of the port address is the bank number.
            if ((port & 0x0C) == 0x08) {
                bank_[port & 3] = cpu_->IoAddressHigh();
                return 0;
            }
            return 0;
        case Map::Psikyo:
            if (port >= 0x04 && port <= 0x07) return ReadYm(static_cast<std::uint8_t>(port - 0x04));
            if (port == 0x08) return latch_;
            return 0;
        case Map::VideoSystem:
            if (port <= 0x03) return ReadYm(port);
            if (port == 0x0C) return latch_;
            return 0;
    }
    return 0;
}

void Z80Ym2610Machine::WritePort(std::uint8_t port, std::uint8_t value) {
    switch (board_.map) {
        case Map::NeoGeo:
            if (port == 0x00) {
                latch_ = 0;
                latchPending_ = false;
                UpdateNmi();
            } else if (port >= 0x04 && port <= 0x07) {
                WriteYm(static_cast<std::uint8_t>(port - 0x04), value);
            } else if (port == 0x08 || port == 0x18) {
                nmiEnabled_ = (port == 0x08);
                UpdateNmi();
            }
            break;
        case Map::Psikyo:
            if (port == 0x00) {
                bank_[0] = static_cast<std::uint8_t>((value >> 4) & 0x03);
            } else if (port >= 0x04 && port <= 0x07) {
                WriteYm(static_cast<std::uint8_t>(port - 0x04), value);
            } else if (port == 0x0C) {
                latchPending_ = false;
                UpdateNmi();
            }
            break;
        case Map::VideoSystem:
            if (port <= 0x03) {
                WriteYm(port, value);
            } else if (port == 0x04) {
                bank_[0] = static_cast<std::uint8_t>(value & 0x03);
            } else if (port == 0x08) {
                latchPending_ = false;
                UpdateNmi();
            }
            break;
    }
}

void Z80Ym2610Machine::UpdateNmi() {
    const bool asserted = latchPending_ && (board_.map != Map::NeoGeo || nmiEnabled_);
    cpu_->SetInputLine(Z80InputLine::Nmi, asserted ? Z80InputLineState::Assert : Z80InputLineState::Clear);
}

void Z80Ym2610Machine::SendCommand(const MusicCommand& command) {
    if (commandSent_) Reset();
    if (command.Value == 0x00) return;
    Latch(static_cast<std::uint8_t>(command.Value));
    commandSent_ = true;
}

void Z80Ym2610Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    renderSink_ = sink;
    if (sink != nullptr && !channelsRegistered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channelsRegistered_ = true;
    }
    for (std::vector<float>& buffer : scratch_) buffer.clear();

    ticks_ += duration.ticks;
    const std::uint64_t target = clockConverter_.TicksToCycles(EmuDuration(ticks_));
    const std::uint64_t budget = target > cycles_ ? target - cycles_ : 0;
    soundSyncCursor_ = 0;
    cpu_->Execute(budget);
    const std::uint64_t consumed = cpu_->CyclesConsumedThisCall();
    SyncSoundDevices(consumed > budget ? consumed : budget);
    cycles_ += consumed;

    renderSink_ = nullptr;
    UpdateRouting();

    const float r = 1.0f - 2.0f * 3.14159265358979f * 30.0f /
                               static_cast<float>(Ym2610DeviceAdapter::kSsgOutputSampleRateHz);
    for (std::uint32_t ch = 0; ch < Ym2610DeviceAdapter::kSsgChannelCount; ++ch) {
        DcBlocker& blocker = ssgDc_[ch];
        for (float& sample : scratch_[Ym2610DeviceAdapter::kSsgBase + ch]) {
            const float out = sample - blocker.prevInput + r * blocker.prevOutput;
            blocker.prevInput = sample;
            blocker.prevOutput = out;
            sample = out;
        }
    }

    if (sink != nullptr) {
        for (std::uint32_t ch = 0; ch < kChannelCount; ++ch) {
            sink->WriteSamples(channels_[ch].Id, scratch_[ch].data(), scratch_[ch].size());
        }
    }
}

void Z80Ym2610Machine::SyncSoundDevices(std::uint64_t cpuCycleMark) {
    if (cpuCycleMark <= soundSyncCursor_) return;
    const std::uint64_t delta = cpuCycleMark - soundSyncCursor_;
    soundSyncCursor_ = cpuCycleMark;
    ym_->Render(delta * (kYm2610Hz / board_.z80Hz), scratch_);
}

void Z80Ym2610Machine::UpdateRouting(bool mark) {
    const Routes& routes = board_.routes;
    const auto apply = [&](LogicalChannel& channel, float toLeft, float toRight) {
        const float sum = toLeft + toRight;
        const float pan = sum > 0.0f ? (toRight - toLeft) / sum : 0.0f;
        const bool changed = sum != channel.RoutingGain || (!channel.PanOverridden && pan != channel.Pan);
        channel.RoutingGain = sum;
        if (!channel.PanOverridden) channel.Pan = pan;
        if (changed && mark && renderSink_ != nullptr) {
            std::size_t position = scratch_[channel.Id].size();
            const std::uint64_t now = cpu_->CyclesConsumedThisCall();
            if (now > soundSyncCursor_) {
                position += static_cast<std::size_t>((now - soundSyncCursor_) * channel.NativeSampleRate /
                                                     board_.z80Hz);
            }
            renderSink_->AddRoutingEvent(channel.Id, position, sum, pan);
        }
    };
    const auto route = [&](LogicalChannel& channel, bool outLeft, bool outRight) {
        apply(channel,
              (outLeft ? routes.fmLeftToLeft : 0.0f) + (outRight ? routes.fmRightToLeft : 0.0f),
              (outLeft ? routes.fmLeftToRight : 0.0f) + (outRight ? routes.fmRightToRight : 0.0f));
    };
    for (std::uint32_t ch = 0; ch < Ym2610DeviceAdapter::kFmChannelCount; ++ch) {
        route(channels_[Ym2610DeviceAdapter::kFmBase + ch], ym_->FmChannelOutputsLeft(ch),
              ym_->FmChannelOutputsRight(ch));
    }
    for (std::uint32_t ch = 0; ch < Ym2610DeviceAdapter::kAdpcmAChannelCount; ++ch) {
        route(channels_[Ym2610DeviceAdapter::kAdpcmABase + ch], ym_->AdpcmAChannelOutputsLeft(ch),
              ym_->AdpcmAChannelOutputsRight(ch));
    }
    route(channels_[Ym2610DeviceAdapter::kAdpcmBBase], ym_->AdpcmBOutputsLeft(), ym_->AdpcmBOutputsRight());
    for (std::uint32_t ch = 0; ch < Ym2610DeviceAdapter::kSsgChannelCount; ++ch) {
        apply(channels_[Ym2610DeviceAdapter::kSsgBase + ch], routes.ssgToLeft, routes.ssgToRight);
    }
}
