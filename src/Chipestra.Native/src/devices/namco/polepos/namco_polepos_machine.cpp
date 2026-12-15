// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_polepos_machine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

// The board is adapted from MAME (tag mame0289), src/mame/namco/polepos.cpp (license:BSD-3-Clause, copyright-holders:
// Ernesto Corvi, Juergen Buchmueller, Alex Pasadyn, Aaron Giles, Nicola Salmoria) and src/mame/namco/namco06.cpp
// (copyright-holders:Mike Harris, Aaron Giles). See THIRD-PARTY-NOTICES.md.

namespace {
// Input ports with nothing pressed (active low), the dip switches at the factory settings of the sets.
constexpr std::uint8_t kIn0 = 0xFF;  // bit 2 is the program-controlled start input (see auto_start_mask_)
constexpr std::uint8_t kDswA = 0xFF;
constexpr std::uint8_t kDswBPolepos = 0x74;
constexpr std::uint8_t kDswBPolepos2 = 0xFF;

// The waveform generator mixes eight voices into four outputs (MAME's MIX_RES is 128 * 8); the board routes them to the
// front and rear speakers at 0.8. A voice's sample is normalised to +-1 for the full waveform (+-8). The stereo output of the
// original board's sound (front and rear speaker pairs folded into two channels) is the mean of the front and the rear speaker
// of a side, so the gain on one side is 0.5 * 0.8 * (front volume + rear volume) * 8 / 1024.
constexpr float kWsgSideGain = 0.5f * 0.8f * 8.0f / 1024.0f;
// The discrete circuit and the engine device feed the four speaker channels at 0.9 and 0.9 * 0.77; each side of the stereo
// output gets the mean of two of them (the front and the rear speaker channel of that side), which is one route's gain; the
// mixer applies half of a channel's gain to each side of a centred channel.
constexpr float kDiscreteGain = 2.0f * 0.9f;
constexpr float kEngineGain = 2.0f * 0.9f * 0.77f;

// ADC0804: 74 conversion clocks of 384kHz, in main-CPU cycles.
// The time the video processors take to answer the request of the game's start-up test.
constexpr std::uint64_t kSubCpuHandshakeCycles = 3'072'000ull * 1172 / 1000;
constexpr std::uint64_t kAdcConversionCycles = 74 * 8;
}  // namespace

NamcoPoleposMachine::NamcoPoleposMachine(Roms roms, DriverConfig driver, Board board)
    : roms_(std::move(roms)), driver_(std::move(driver)), board_(board) {
    roms_.program.resize(0x3000, 0);
    roms_.wave.resize(NamcoWsgDeviceAdapter::kWaveRomSize, 0);
    roms_.voice.resize(0x8000, 0);
    roms_.engine.resize(0x4000, 0);
    roms_.mcu51.resize(0x400, 0);
    roms_.mcu52.resize(0x400, 0);
    roms_.mcu53.resize(0x400, 0);
    roms_.mcu54.resize(0x400, 0);
}

NamcoPoleposMachine::~NamcoPoleposMachine() = default;

void NamcoPoleposMachine::Initialize() {
    auto cpu = std::make_unique<MameDerivedZ80Adapter>();
    cpu_ = cpu.get();
    if (fetch_observer_) cpu_->SetOpcodeFetchObserverForTest(fetch_observer_);
    device_manager_.Add(std::move(cpu));
    auto chip = std::make_unique<NamcoWsgDeviceAdapter>(NamcoWsgDeviceAdapter::Type::PolePos, roms_.wave);
    chip_ = chip.get();
    chip_->Configure(48000);
    device_manager_.Add(std::move(chip));

    const std::uint8_t dswB = board_ == Board::Polepos ? kDswBPolepos : kDswBPolepos2;
    mcu51_ = std::make_unique<Namco51xx>(
        roms_.mcu51,
        std::array<Namco51xx::InputFn, 4>{[dswB] { return static_cast<std::uint8_t>(dswB & 0x0f); },
                                          [dswB] { return static_cast<std::uint8_t>(dswB >> 4); },
                                          [this] { return static_cast<std::uint8_t>(((kIn0 & ~0x04) | (auto_start_mask_ ? 0x04 : 0)) & 0x0f); },
                                          [this] { return static_cast<std::uint8_t>((((kIn0 & ~0x04) | (auto_start_mask_ ? 0x04 : 0)) >> 4) & 0x0f); }},
        [](std::uint8_t) {});
    mcu52_ = std::make_unique<Namco52xx>(
        roms_.mcu52, [this](std::uint16_t address) -> std::uint8_t { return address < roms_.voice.size() ? roms_.voice[address] : 0xff; },
        [this](std::uint8_t value) {
            const std::uint64_t t = mcu52_->LocalCpuCycles();
            SyncDiscrete(t);
            discrete_->Write52xx(value);
            if (mcu_output_observer_) mcu_output_observer_(t, 3, value);
        });
    // The steering wheel is not touched: no change, no delta.
    mcu53_ = std::make_unique<Namco53xx>(
        roms_.mcu53, std::array<Namco53xx::InputFn, 4>{[] { return std::uint8_t{0}; }, [] { return std::uint8_t{0}; },
                                                       [] { return static_cast<std::uint8_t>(kDswA & 0x0f); },
                                                       [] { return static_cast<std::uint8_t>(kDswA >> 4); }});
    mcu54_ = std::make_unique<Namco54xx>(roms_.mcu54, [this](int output, std::uint8_t value) {
        const std::uint64_t t = mcu54_->LocalCpuCycles();
        SyncDiscrete(t);
        discrete_->Write54xx(output, value);
        if (mcu_output_observer_) mcu_output_observer_(t, output, value);
    });
    if (mcu54_fetch_observer_) mcu54_->Cpu().SetFetchObserverForTest(mcu54_fetch_observer_);
    engine_ = std::make_unique<polepos_circuits::EngineSound>(roms_.engine, static_cast<std::uint32_t>(kCpuHz));
    discrete_ = std::make_unique<polepos_circuits::DiscreteCircuit>();

    cpu_->SetMemoryCallbacks([this](std::uint16_t addr) { return CpuRead(addr); },
                             [this](std::uint16_t addr, std::uint8_t value) { CpuWrite(addr, value); });
    cpu_->SetIoCallbacks(
        [this](std::uint8_t port) -> std::uint8_t {
            if (port != 0) return 0xFF;
            const std::uint64_t now = Now();
            AdcInterruptActive(now);
            adc_intr_ = false;
            return adc_result_;
        },
        [this](std::uint8_t port, std::uint8_t) {
            if (port != 0) return;
            const std::uint64_t now = Now();
            AdcInterruptActive(now);
            adc_intr_ = false;
            if (!adc_busy_) {
                adc_busy_ = true;
                adc_end_ = now + kAdcConversionCycles;
            }
        });
    cpu_->SetInterruptAcknowledgeCallback([]() -> std::uint32_t { return 0xFF; });

    channels_.clear();
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel channel;
        channel.Id = v;
        channel.DeviceName = "WSG (TTL)";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = 192000;
        channel.RoutingGain = 0.0f;
        channels_.push_back(std::move(channel));
    }
    {
        LogicalChannel channel;
        channel.Id = 8;
        channel.DeviceName = "Engine";
        channel.ChannelName = "Engine";
        channel.NativeSampleRate = polepos_circuits::EngineSound::kOutputRate;
        channel.RoutingGain = kEngineGain;
        channels_.push_back(std::move(channel));
    }
    for (std::uint32_t n = 0; n < 3; ++n) {
        LogicalChannel channel;
        channel.Id = 9 + n;
        channel.DeviceName = "54XX";
        channel.ChannelName = "Noise" + std::to_string(n + 1);
        channel.NativeSampleRate = polepos_circuits::DiscreteCircuit::kRate;
        channel.RoutingGain = kDiscreteGain;
        channels_.push_back(std::move(channel));
    }
    {
        LogicalChannel channel;
        channel.Id = 12;
        channel.DeviceName = "52XX";
        channel.ChannelName = "Voice";
        channel.NativeSampleRate = polepos_circuits::DiscreteCircuit::kRate;
        channel.RoutingGain = kDiscreteGain;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    wsg_scratch_.assign(chip_->VoiceCount(), {});

    PowerOn();
    RunBootWarmup();
    CaptureSnapshot();
    // The first request starts from the same state as every later one.
    RestoreSnapshot();
}

void NamcoPoleposMachine::PowerOn() {
    ram_.fill(0);
    nvram_.fill(0xFF);
    video_ram_.fill(0);
    chip_->Reset();
    cpu_->Reset();
    engine_->Reset();
    discrete_->Reset();
    mcu51_->PowerOn();
    mcu52_->PowerOn();
    mcu53_->PowerOn();
    mcu54_->PowerOn();
    latch_ = 0;
    auto_start_mask_ = false;
    adc_select_ = false;
    n06_control_ = 0;
    n06_timer_state_ = false;
    n06_read_stretch_ = false;
    n06_timer_running_ = false;
    n06_next_toggle_ = 0;
    n06_period_ = 0;
    adc_end_ = 0;
    adc_busy_ = false;
    adc_intr_ = false;
    adc_result_ = 0;
    handshake_done_at_ = 0;
    cumulative_ticks_ = 0;
    cpu_cycles_done_ = 0;
    line_index_ = 0;
    wsg_clocks_done_ = 0;
    engine_done_ = 0;
    discrete_done_ = 0;
    repeated_.clear();
    hold_frames_left_ = 0;
    hold_end_.clear();
    command_sent_since_reset_ = false;
}

void NamcoPoleposMachine::CaptureSnapshot() {
    snapshot_.cpu = cpu_->SaveState();
    snapshot_.ram = ram_;
    snapshot_.nvram = nvram_;
    snapshot_.video_ram = video_ram_;
    snapshot_.m51 = mcu51_->Save();
    snapshot_.m52 = mcu52_->Save();
    snapshot_.m53 = mcu53_->Save();
    snapshot_.m54 = mcu54_->Save();
    snapshot_.latch = latch_;
    snapshot_.auto_start_mask = auto_start_mask_;
    snapshot_.adc_select = adc_select_;
    snapshot_.n06_control = n06_control_;
    snapshot_.n06_timer_state = n06_timer_state_;
    snapshot_.n06_read_stretch = n06_read_stretch_;
    snapshot_.n06_timer_running = n06_timer_running_;
    snapshot_.n06_next_toggle = n06_next_toggle_;
    snapshot_.n06_period = n06_period_;
    snapshot_.adc_end = adc_end_;
    snapshot_.adc_busy = adc_busy_;
    snapshot_.adc_intr = adc_intr_;
    snapshot_.adc_result = adc_result_;
    snapshot_.handshake_done_at = handshake_done_at_;
    snapshot_.cumulative_ticks = cumulative_ticks_;
    snapshot_.cpu_cycles_done = cpu_cycles_done_;
    snapshot_.line_index = line_index_;
    snapshot_.wsg_clocks_done = wsg_clocks_done_;
    snapshot_.engine_done = engine_done_;
    snapshot_.discrete_done = discrete_done_;
    snapshot_.engine = std::make_unique<polepos_circuits::EngineSound>(*engine_);
    snapshot_.discrete = std::make_unique<polepos_circuits::DiscreteCircuit>(*discrete_);
    snapshot_.valid = true;
}

void NamcoPoleposMachine::RestoreSnapshot() {
    if (!snapshot_.valid) {
        PowerOn();
        return;
    }
    cpu_->RestoreState(snapshot_.cpu);
    ram_ = snapshot_.ram;
    nvram_ = snapshot_.nvram;
    video_ram_ = snapshot_.video_ram;
    mcu51_->Restore(snapshot_.m51);
    mcu52_->Restore(snapshot_.m52);
    mcu53_->Restore(snapshot_.m53);
    mcu54_->Restore(snapshot_.m54);
    latch_ = snapshot_.latch;
    auto_start_mask_ = snapshot_.auto_start_mask;
    adc_select_ = snapshot_.adc_select;
    n06_control_ = snapshot_.n06_control;
    n06_timer_state_ = snapshot_.n06_timer_state;
    n06_read_stretch_ = snapshot_.n06_read_stretch;
    n06_timer_running_ = snapshot_.n06_timer_running;
    n06_next_toggle_ = snapshot_.n06_next_toggle;
    n06_period_ = snapshot_.n06_period;
    adc_end_ = snapshot_.adc_end;
    adc_busy_ = snapshot_.adc_busy;
    adc_intr_ = snapshot_.adc_intr;
    adc_result_ = snapshot_.adc_result;
    handshake_done_at_ = snapshot_.handshake_done_at;
    cumulative_ticks_ = snapshot_.cumulative_ticks;
    cpu_cycles_done_ = snapshot_.cpu_cycles_done;
    line_index_ = snapshot_.line_index;
    wsg_clocks_done_ = snapshot_.wsg_clocks_done;
    engine_done_ = snapshot_.engine_done;
    discrete_done_ = snapshot_.discrete_done;
    // The sound chips are written again by the program at every frame.
    chip_->Reset();
    chip_->SetSoundEnable((latch_ & 4) != 0);
    // The analogue circuits are in the state the start-up run left them in (their filters hold the output of the idle
    // chips), so a request does not start with a step.
    *engine_ = *snapshot_.engine;
    *discrete_ = *snapshot_.discrete;
    repeated_.clear();
    hold_frames_left_ = 0;
    hold_end_.clear();
    command_sent_since_reset_ = false;
}

void NamcoPoleposMachine::Reset() {
    RestoreSnapshot();
    channels_registered_ = false;
}

void NamcoPoleposMachine::Shutdown() {}

std::vector<LogicalChannel>& NamcoPoleposMachine::LogicalChannels() { return channels_; }

// ---- the main CPU's bus ----

std::uint8_t NamcoPoleposMachine::CpuRead(std::uint16_t address) {
    if (address < 0x3000) return roms_.program[address];
    if (address < 0x4000) return nvram_[address & 0x7FF];
    if (address < 0x5800) {
        if (address == 0x4048 && handshake_done_at_ != 0 && Now() >= handshake_done_at_) {
            video_ram_[0x48] = 0;
            handshake_done_at_ = 0;
        }
        return video_ram_[address - 0x4000];
    }
    if (address >= 0x8000 && address < 0x9000) {
        const std::uint16_t offset = address & 0x3FF;
        if (offset < 0x3C0) return ram_[offset];
        SyncWsg(Now());
        return chip_->ReadRegister(static_cast<std::uint16_t>(offset - 0x3C0));
    }
    if (address >= 0x9000 && address < 0xA000) return (address & 0x100) ? n06_control_ : Namco06DataRead();
    if (address >= 0xA000 && address < 0xB000 && (address & 0x300) == 0) {
        // READY: bit 1 low in the lower half of the picture, bit 3 high while the converter has not ended.
        std::uint8_t result = 0xFF;
        const std::uint64_t now = Now();
        const std::uint64_t line = (now / kCyclesPerLine + kFirstLine) % kLinesPerFrame;
        if (line >= 128) result ^= 0x02;
        if (!AdcInterruptActive(now)) result ^= 0x00;
        else result ^= 0x08;
        return result;
    }
    return 0;
}

void NamcoPoleposMachine::CpuWrite(std::uint16_t address, std::uint8_t value) {
    if (address >= 0x3000 && address < 0x4000) {
        nvram_[address & 0x7FF] = value;
        return;
    }
    if (address >= 0x4000 && address < 0x5800) {
        // The game starts the video processors and waits for them to clear the flag at 0x4048 and to leave a zero result at
        // 0x4049. The video processors are not run, so the request is answered at once with "no error".
        // (Only the store instruction "ld (0x4048),a" is the request: the memory tests write the cell like any other.)
        if (address == 0x4048) {
            const std::uint16_t pc = cpu_->Snapshot().pc;
            const std::uint8_t* code = roms_.program.data();
            if (pc >= 3 && pc < 0x3000 && code[pc - 3] == 0x32 && code[pc - 2] == 0x48 && code[pc - 1] == 0x40) {
                video_ram_[0x48] = value;
                video_ram_[0x49] = 0;
                handshake_done_at_ = Now() + kSubCpuHandshakeCycles;
                return;
            }
        }
        video_ram_[address - 0x4000] = value;
        return;
    }
    if (address >= 0x8000 && address < 0x9000) {
        const std::uint16_t offset = address & 0x3FF;
        if (register_observer_) register_observer_(Now(), address, value);
        if (offset < 0x3C0) {
            ram_[offset] = value;
        } else {
            SyncWsg(Now());
            chip_->WriteRegister(static_cast<std::uint16_t>(offset - 0x3C0), value);
        }
        return;
    }
    if (address >= 0x9000 && address < 0xA000) {
        if (bus_observer_) bus_observer_(Now(), address, value);
        if (address & 0x100) Namco06ControlWrite(value);
        else Namco06DataWrite(value);
        return;
    }
    if (address >= 0xA000 && address < 0xB000) {
        switch (address & 0x300) {
            case 0x000:
                LatchWrite(address & 7u, value);
                break;
            case 0x100:  // watchdog
                break;
            case 0x200:
            case 0x300: {
                const std::uint64_t now = Now();
                SyncEngine(now);
                if ((address & 0x300) == 0x200) engine_->WriteLsb(value);
                else engine_->WriteMsb(value);
                if (engine_observer_) engine_observer_(now, (address & 0x300) == 0x200 ? 0 : 1, value);
                break;
            }
        }
    }
}

// The board's LS259: the low address bits pick the output, data bit 0 is the new level.
void NamcoPoleposMachine::LatchWrite(unsigned output, std::uint8_t value) {
    const bool level = (value & 1) != 0;
    latch_ = static_cast<std::uint8_t>((latch_ & ~(1u << output)) | (level ? (1u << output) : 0));
    const std::uint64_t now = Now();
    switch (output) {
        case 0:
            if (!level) cpu_->SetInputLine(Z80InputLine::Irq, Z80InputLineState::Clear);
            break;
        case 1:
            RunMcusTo(now);
            mcu51_->SetRun(level);
            mcu52_->SetRun(level);
            mcu53_->SetRun(level);
            mcu54_->SetRun(level);
            break;
        case 2:
            SyncWsg(now);
            chip_->SetSoundEnable(level);
            SyncEngine(now);
            engine_->Clson(level);
            break;
        case 3:
            adc_select_ = level;
            break;
        case 6:
            auto_start_mask_ = !level;
            break;
        default:
            break;
    }
}

// ---- the 06XX ----

std::uint8_t NamcoPoleposMachine::Namco06DataRead() {
    RunMcusTo(Now());
    if ((n06_control_ & 0x10) == 0) return 0;
    std::uint8_t result = 0xFF;
    if (n06_control_ & 1) result &= mcu51_->Read();
    if (n06_control_ & 2) result &= mcu53_->Read();
    return result;
}

void NamcoPoleposMachine::Namco06DataWrite(std::uint8_t data) {
    const std::uint64_t now = Now();
    RunMcusTo(now);
    if (n06_control_ & 0x10) return;
    if (n06_control_ & 1) {
        mcu51_->Write(data);
    }
    if (n06_control_ & 4) {
        mcu52_->Write(data);
    }
    if (n06_control_ & 8) {
        mcu54_->Write(data);
    }
}

void NamcoPoleposMachine::Namco06ControlWrite(std::uint8_t data) {
    const std::uint64_t now = Now();
    RunMcusTo(now);
    n06_control_ = data;
    if ((data & 0xE0) == 0) {
        n06_timer_running_ = false;
        n06_timer_state_ = false;
        cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Clear);
        mcu51_->ChipSelect(false);
        mcu53_->ChipSelect(false);
        mcu52_->ChipSelect(false);
        mcu54_->ChipSelect(false);
        return;
    }
    if (data & 0x10) {
        cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Clear);
        n06_read_stretch_ = true;
    } else {
        n06_read_stretch_ = false;
    }
    const unsigned divisor = 1u << ((data & 0xE0) >> 5);
    // The chip's clock is 24.576MHz / 8 / 64 = 48kHz, 64 main-CPU cycles; the timer toggles at twice that rate / divisor.
    n06_period_ = 64ull * divisor / 2;
    n06_next_toggle_ = (now / 64 + 1) * 64;
    n06_timer_running_ = true;
}

void NamcoPoleposMachine::Namco06Toggle() {
    n06_timer_state_ = !n06_timer_state_;
    if (n06_timer_state_) mcu51_->SetReadMode((n06_control_ & 0x10) != 0);
    if (n06_timer_state_ && !n06_read_stretch_) cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Assert);
    else cpu_->SetInputLine(Z80InputLine::Nmi, Z80InputLineState::Clear);
    n06_read_stretch_ = false;
    mcu51_->ChipSelect((n06_control_ & 1) && n06_timer_state_);
    mcu53_->ChipSelect((n06_control_ & 2) && n06_timer_state_);
    mcu52_->ChipSelect((n06_control_ & 4) && n06_timer_state_);
    mcu54_->ChipSelect((n06_control_ & 8) && n06_timer_state_);
}

bool NamcoPoleposMachine::AdcInterruptActive(std::uint64_t now) {
    if (adc_busy_ && now >= adc_end_) {
        adc_busy_ = false;
        adc_result_ = 0;  // the pedals are not pressed
        adc_intr_ = true;
    }
    return adc_intr_;
}

// ---- time ----

void NamcoPoleposMachine::RunMcusTo(std::uint64_t cycles) {
    mcu51_->RunTo(cycles);
    mcu53_->RunTo(cycles);
    // The 52XX and 54XX write the analogue circuit at an audio rate, so they advance together in steps of one
    // discrete sample and their writes reach the circuit in time order.
    std::uint64_t at = std::min(mcu54_->LocalCpuCycles(), mcu52_->LocalCpuCycles());
    while (at < cycles) {
        at = std::min<std::uint64_t>(cycles, (at / 64 + 1) * 64);
        mcu54_->RunTo(at);
        mcu52_->RunTo(at);
    }
}

void NamcoPoleposMachine::SyncWsg(std::uint64_t cycles) {
    const std::uint64_t clocks = cycles / 64;
    if (clocks <= wsg_clocks_done_) return;
    chip_->Render(clocks - wsg_clocks_done_, wsg_scratch_);
    wsg_clocks_done_ = clocks;
}

void NamcoPoleposMachine::SyncEngine(std::uint64_t cycles) {
    const std::uint64_t samples = cycles / 128;
    if (samples <= engine_done_) return;
    engine_->Render(samples - engine_done_, engine_scratch_);
    engine_done_ = samples;
}

void NamcoPoleposMachine::SyncDiscrete(std::uint64_t cycles) {
    const std::uint64_t samples = cycles / 64;
    std::array<float, 4> out{};
    while (discrete_done_ < samples) {
        discrete_->Step(out);
        for (int n = 0; n < 4; ++n) discrete_scratch_[n].push_back(out[n]);
        ++discrete_done_;
    }
}

void NamcoPoleposMachine::RunCpuTo(std::uint64_t target) {
    // One instruction at a time: a write to the 06XX can start its timer in the middle of the run, and the timer's first edge
    // must then be handled right after that instruction (the board's scheduler does the same).
    while (cpu_cycles_done_ < target) {
        if (n06_timer_running_ && cpu_cycles_done_ >= n06_next_toggle_) break;
        const std::uint64_t used = cpu_->Execute(1);
        cpu_cycles_done_ += used;
        if (used == 0) break;
    }
}

void NamcoPoleposMachine::ProcessLine(std::uint64_t lineIndex) {
    const std::uint32_t line = static_cast<std::uint32_t>((lineIndex + kFirstLine) % kLinesPerFrame);
    if (line == 0) {
        // The video processors reset the counter the game's interrupt routine counts up; when it runs out the game restarts.
        if ((latch_ & 0x30) == 0x30) video_ram_[0x15D] = 0x88;
        for (const auto& [address, value] : repeated_) CpuWrite(address, value);
        if (hold_frames_left_ > 0 && --hold_frames_left_ == 0) {
            // The game's program clears the request at the end of the entry.
            for (const auto& [address, value] : hold_end_) CpuWrite(address, value);
            repeated_.clear();
        }
    }
    if (line == 16) mcu51_->VBlank(false);
    if ((line == 64 || line == 192) && (latch_ & 1)) cpu_->SetInputLine(Z80InputLine::Irq, Z80InputLineState::Assert);
    if (line == 240) mcu51_->VBlank(true);
}

void NamcoPoleposMachine::RunBlock(std::uint64_t endCycles) {
    while (cpu_cycles_done_ < endCycles) {
        std::uint64_t target = endCycles;
        const std::uint64_t lineTime = line_index_ * kCyclesPerLine;
        target = std::min(target, lineTime);
        if (n06_timer_running_) target = std::min(target, n06_next_toggle_);
        if (target > cpu_cycles_done_) RunCpuTo(target);
        // Events that have come due; the chips run up to the event first.
        bool progressed = false;
        if (line_index_ * kCyclesPerLine <= cpu_cycles_done_ && line_index_ * kCyclesPerLine <= endCycles) {
            RunMcusTo(line_index_ * kCyclesPerLine);
            ProcessLine(line_index_);
            ++line_index_;
            progressed = true;
        }
        if (n06_timer_running_ && n06_next_toggle_ <= cpu_cycles_done_ && n06_next_toggle_ <= endCycles) {
            RunMcusTo(n06_next_toggle_);
            Namco06Toggle();
            n06_next_toggle_ += n06_period_;
            progressed = true;
        }
        if (!progressed && cpu_cycles_done_ >= target && target == endCycles) break;
    }
    RunMcusTo(endCycles);
}

void NamcoPoleposMachine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : wsg_scratch_) buffer.clear();
    engine_scratch_.clear();
    for (std::vector<float>& buffer : discrete_scratch_) buffer.clear();

    cumulative_ticks_ += duration.ticks;
    const std::uint64_t endCycles = cumulative_ticks_ * kCyclesPerTick;
    RunBlock(endCycles);
    SyncWsg(endCycles);
    SyncEngine(endCycles);
    SyncDiscrete(endCycles);

    if (sink != nullptr) {
        for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) sink->WriteSamples(channels_[v].Id, wsg_scratch_[v].data(), wsg_scratch_[v].size());
        sink->WriteSamples(channels_[8].Id, engine_scratch_.data(), engine_scratch_.size());
        for (int n = 0; n < 4; ++n) sink->WriteSamples(channels_[9 + n].Id, discrete_scratch_[n].data(), discrete_scratch_[n].size());
    }
    UpdateChannelRouting();
}

void NamcoPoleposMachine::UpdateChannelRouting() {
    for (std::uint32_t v = 0; v < chip_->VoiceCount(); ++v) {
        LogicalChannel& channel = channels_[v];
        const float left = kWsgSideGain * static_cast<float>(chip_->VoiceVolume(v, 0) + chip_->VoiceVolume(v, 2));
        const float right = kWsgSideGain * static_cast<float>(chip_->VoiceVolume(v, 1) + chip_->VoiceVolume(v, 3));
        const float total = left + right;
        channel.RoutingGain = total;
        if (!channel.PanOverridden) channel.Pan = total > 0.0f ? (right - left) / total : 0.0f;
    }
    for (std::size_t n = 8; n < channels_.size(); ++n) {
        if (!channels_[n].PanOverridden) channels_[n].Pan = 0.0f;
    }
}

void NamcoPoleposMachine::RunBootWarmup() {
    const std::uint64_t total = static_cast<std::uint64_t>(driver_.warmupMs) * kNativeRuntimeTickRateHz / 1000;
    const std::uint64_t beforeBytes = total > kNativeRuntimeTickRateHz ? total - kNativeRuntimeTickRateHz : 0;
    std::uint64_t rendered = 0;
    for (; rendered < beforeBytes; rendered += kBlockTicks) Render(EmuDuration{kBlockTicks}, nullptr);
    for (const NamcoPacmanMachine::RamByte& byte : driver_.initialBytes) CpuWrite(byte.address, byte.value);
    for (; rendered < total; rendered += kBlockTicks) Render(EmuDuration{kBlockTicks}, nullptr);
}

void NamcoPoleposMachine::SendCommand(const MusicCommand& command) {
    // A control track (the Music Stop) makes no request: the sound program has no "silence everything" request, so the
    // Machine goes back to the state after its start-up run, which is silent.
    if ((command.Auxiliary & kControlTrackBit) != 0) {
        if (command_sent_since_reset_) Reset();
        return;
    }
    // The game's sound routine has no "silence everything" request: start from the state after the start-up run.
    if (command_sent_since_reset_) Reset();
    const NamcoPacmanMachine::Request* request = nullptr;
    for (const NamcoPacmanMachine::Request& r : driver_.requests) {
        if (r.command == command.Value) request = &r;
    }
    if (request == nullptr) return;
    repeated_.clear();
    hold_frames_left_ = request->holdFrames;
    hold_end_.clear();
    for (const NamcoPacmanMachine::RamByte& byte : request->bytes) {
        CpuWrite(byte.address, byte.value);
        if ((command.Auxiliary & kRepeatRequestBit) != 0) repeated_.emplace_back(byte.address, byte.value);
        if (request->holdFrames > 0) {
            // When the request is cleared a byte goes back to the value the start-up gives it (0 if it has none).
            std::uint8_t back = 0;
            for (const NamcoPacmanMachine::RamByte& initial : driver_.initialBytes) {
                if (initial.address == byte.address) back = initial.value;
            }
            hold_end_.emplace_back(byte.address, back);
        }
    }
    command_sent_since_reset_ = true;
}

bool NamcoPoleposMachine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    if (command.Kind == MusicCommandKind::Effect) return false;
    for (const NamcoPacmanMachine::Request& r : driver_.requests) {
        if (r.command == command.Value) return true;
    }
    return false;
}

void NamcoPoleposMachine::OnPanOverrideCleared(std::uint32_t) {}
