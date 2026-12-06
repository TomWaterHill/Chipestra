// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Portions derived from MAME (src/mame/sega/dsbz80.cpp and src/mame/sega/dsb2.cpp); see THIRD-PARTY-NOTICES.md.
#include "devices/sega/model3/dsb_unit.h"

#include <algorithm>

namespace {

// The decoder's samples are scaled by the volume (0 to 127) and 32768 * 128 to reach [-1, 1].
constexpr float kSampleScale = 1.0f / (32768.0f * 128.0f);

// The next stereo sample of the buffer with the volume and the channel selection of MAME's two DSB devices (0 = stereo, 1 = left on both
// channels, 2 = right on both channels).
void TakeFromBuffer(MpegOutput& output, std::uint8_t volume, std::uint8_t pan, float& left, float& right) {
    const float l = static_cast<float>(output.buffer[static_cast<std::size_t>(output.audio_pos) * 2]) * volume * kSampleScale;
    const float r = static_cast<float>(output.buffer[static_cast<std::size_t>(output.audio_pos) * 2 + 1]) * volume * kSampleScale;
    switch (pan) {
        case 1: left = l; right = l; break;
        case 2: left = r; right = r; break;
        default: left = l; right = r; break;   // 0 = stereo (3 is not used)
    }
    ++output.audio_pos;
}

}  // namespace

void DsbUnit::Reset() {
    samples_made_ = 0;
    left_.clear();
    right_.clear();
    ResetBoard();
}

void DsbUnit::RunTo(std::uint64_t boardCycles) {
    for (;;) {
        const std::uint64_t nextSample = (samples_made_ + 1) * kBoardHz / kOutputRate;
        if (nextSample > boardCycles) break;
        RunCpuTo(nextSample);
        float l = 0.0f, r = 0.0f;
        if (!NextSample(l, r)) { l = 0.0f; r = 0.0f; }
        left_.push_back(l);
        right_.push_back(r);
        ++samples_made_;
    }
    RunCpuTo(boardCycles);
}

// ---- Dsb1Unit ----

Dsb1Unit::Dsb1Unit(std::vector<std::uint8_t> program, std::vector<std::uint8_t> mpeg)
    : program_(std::move(program)), mpeg_rom_(std::move(mpeg)), ram_(0x8000, 0), output_(mpeg_rom_.data()) {
    cpu_ = std::make_unique<MameDerivedZ80Adapter>();
    cpu_->SetMemoryCallbacks([this](std::uint16_t address) { return ReadMemory(address); },
                             [this](std::uint16_t address, std::uint8_t value) { WriteMemory(address, value); });
    cpu_->SetIoCallbacks([this](std::uint8_t port) { return ReadPort(port); },
                         [this](std::uint8_t port, std::uint8_t value) { WritePort(port, value); });
    ResetBoard();
}

void Dsb1Unit::ResetBoard() {
    std::fill(ram_.begin(), ram_.end(), std::uint8_t{0});
    uart_.Reset();
    output_.Clear();
    cpu_cycles_ = 0;
    mp_start_ = mp_end_ = lp_start_ = lp_end_ = start_ = end_ = 0;
    mp_pos_ = 0;
    mp_vol_ = 0x7F;
    mp_pan_ = 0;
    state_ = 0;
    cpu_->Reset();
    UpdateIrq();
}

void Dsb1Unit::UpdateIrq() {
    cpu_->SetInputLine(Z80InputLine::Irq, uart_.RxReadyPin() ? Z80InputLineState::Assert : Z80InputLineState::Clear);
}

void Dsb1Unit::ReceiveByte(std::uint8_t value) {
    uart_.Receive(value);
    UpdateIrq();
}

std::uint8_t Dsb1Unit::ReadMemory(std::uint16_t address) {
    if (address < 0x8000) return address < program_.size() ? program_[address] : std::uint8_t{0};
    return ram_[address - 0x8000];
}

void Dsb1Unit::WriteMemory(std::uint16_t address, std::uint8_t value) {
    if (address >= 0x8000) ram_[address - 0x8000] = value;
}

std::uint8_t Dsb1Unit::ReadPort(std::uint8_t port) {
    switch (port) {
        case 0xE2: return static_cast<std::uint8_t>(((static_cast<std::uint32_t>(mp_pos_) >> 3) >> 16) & 0xFF);
        case 0xE3: return static_cast<std::uint8_t>(((static_cast<std::uint32_t>(mp_pos_) >> 3) >> 8) & 0xFF);
        case 0xE4: return static_cast<std::uint8_t>((static_cast<std::uint32_t>(mp_pos_) >> 3) & 0xFF);
        case 0xF0: {
            const std::uint8_t value = uart_.DataRead();
            UpdateIrq();
            return value;
        }
        case 0xF1: return uart_.StatusRead();
        default: return 0;
    }
}

void Dsb1Unit::WritePort(std::uint8_t port, std::uint8_t value) {
    switch (port) {
        case 0xE0:   // trigger
            Trace("trigger", value, static_cast<std::uint32_t>(mp_pos_) / 8);
            state_ = value;
            if (value == 0) {
                state_ = 0;
                output_.audio_pos = output_.audio_avail = 0;
            } else if (value == 1 || value == 2) {
                mp_pos_ = static_cast<int>(mp_start_ * 8);
            }
            break;
        case 0xE2: start_ = (start_ & 0x00FFFFu) | (static_cast<std::uint32_t>(value) << 16); break;
        case 0xE3: start_ = (start_ & 0xFF00FFu) | (static_cast<std::uint32_t>(value) << 8); break;
        case 0xE4:
            start_ = (start_ & 0xFFFF00u) | value;
            // Writes while a stream plays are latched: the next stream starts from them when the current one ends.
            Trace(state_ == 0 ? "start" : "loopstart", start_);
            if (state_ == 0) mp_start_ = start_;
            else lp_start_ = start_;
            break;
        case 0xE5: end_ = (end_ & 0x00FFFFu) | (static_cast<std::uint32_t>(value) << 16); break;
        case 0xE6: end_ = (end_ & 0xFF00FFu) | (static_cast<std::uint32_t>(value) << 8); break;
        case 0xE7:
            end_ = (end_ & 0xFFFF00u) | value;
            Trace(state_ == 0 ? "end" : "loopend", end_);
            if (state_ == 0) mp_end_ = end_;
            else lp_end_ = end_;
            break;
        case 0xE8: mp_vol_ = static_cast<std::uint8_t>(~value & 0x7F); break;
        case 0xE9: mp_pan_ = value & 3; break;
        case 0xF0: uart_.DataWrite(value); break;
        case 0xF1: uart_.ControlWrite(value); UpdateIrq(); break;
        default: break;
    }
}

void Dsb1Unit::RunCpuTo(std::uint64_t boardCycles) {
    const std::uint64_t target = boardCycles * kCpuHz / kBoardHz;
    while (cpu_cycles_ < target) {
        const std::uint64_t used = cpu_->Execute(target - cpu_cycles_);
        cpu_cycles_ += used != 0 ? used : target - cpu_cycles_;
    }
}

bool Dsb1Unit::NextSample(float& left, float& right) {
    for (;;) {
        if (output_.audio_pos < output_.audio_avail) {
            TakeFromBuffer(output_, mp_vol_, mp_pan_, left, right);
            return true;
        }
        if (state_ == 0) return false;
        int sampleRate = 0, channels = 0;
        // The end address the firmware writes is the address of the stream's last byte: from a stream's start to one byte after its
        // end address is a whole number of frames, so the decoder may read that byte too.
        const bool ok = output_.decoder.decode_buffer(mp_pos_, static_cast<int>((mp_end_ + 1) * 8), output_.buffer.data(), output_.audio_avail,
                                                      sampleRate, channels);
        if (ok) {
            if (sampleRate != last_rate_ || channels != last_channels_) {
                Trace("format", static_cast<std::uint32_t>(sampleRate), static_cast<std::uint32_t>(channels));
                last_rate_ = sampleRate;
                last_channels_ = channels;
            }
            output_.audio_pos = 0;
        } else if (state_ == 2) {
            Trace("loopback", static_cast<std::uint32_t>(mp_pos_) / 8, lp_start_);
            // A stream that cannot be decoded from its loop start is dropped, to stop a loop on nothing.
            if (static_cast<std::uint32_t>(mp_pos_) == lp_start_ * 8) state_ = 0;
            mp_pos_ = static_cast<int>(lp_start_ * 8);
            if (lp_end_ != 0) mp_end_ = lp_end_;
        } else {
            Trace("streamend", static_cast<std::uint32_t>(mp_pos_) / 8, mp_end_);
            state_ = 0;
        }
    }
}

// ---- Dsb2Unit ----

Dsb2Unit::Dsb2Unit(std::vector<std::uint8_t> program, std::vector<std::uint8_t> mpeg)
    : program_(std::move(program)), mpeg_rom_(std::move(mpeg)), ram_(0x20000, 0), output_(mpeg_rom_.data()) {
    cpu_ = std::make_unique<MameDerivedM68000Adapter>();
    cpu_->SetStandardTimings(true);
    cpu_->SetExactJumpTimings(true);
    cpu_->SetMemoryCallbacks([this](std::uint32_t address) { return Read(address); },
                             [this](std::uint32_t address, std::uint8_t value) { Write(address, value); });
    cpu_->SetAutovectorAcknowledgeCallback([this](std::uint8_t level) {
        // The 1kHz timer's interrupt is a HOLD_LINE: it clears when the CPU takes it.
        if (level == 2) {
            irq2_pending_ = false;
            UpdateIrq();
        }
    });
    ResetBoard();
}

void Dsb2Unit::ResetBoard() {
    std::fill(ram_.begin(), ram_.end(), std::uint8_t{0});
    uart_.Reset();
    output_.Clear();
    cpu_cycles_ = 0;
    timer_ticks_ = 0;
    irq2_pending_ = false;
    command_ = Command::Idle;
    mp_start_ = mp_end_ = start_ = end_ = 0;
    lp_start_ = 0;
    loop_ = false;
    mp_pos_ = 0;
    std::fill(&gain_[0][0], &gain_[0][0] + 16, std::uint8_t{0});
    pending_gain_ = 0;
    player_ = 0;
    playing_ = false;
    cpu_->SetInterruptLevel(0);
    cpu_->Reset();
}

void Dsb2Unit::UpdateIrq() {
    std::uint8_t level = 0;
    if (irq2_pending_) level = 2;
    else if (uart_.RxReadyPin()) level = 1;
    cpu_->SetInterruptLevel(level);
}

void Dsb2Unit::ReceiveByte(std::uint8_t value) {
    uart_.Receive(value);
    UpdateIrq();
}

std::uint8_t Dsb2Unit::Read(std::uint32_t address) {
    address &= 0xFFFFFF;
    if (address < 0x20000) return address < program_.size() ? program_[address] : std::uint8_t{0};
    if (address >= 0xF00000 && address < 0xF20000) return ram_[address - 0xF00000];
    if (address == 0xC00001) {
        const std::uint8_t value = uart_.DataRead();
        UpdateIrq();
        return value;
    }
    if (address == 0xC00003) return uart_.StatusRead();
    if (address == 0xE80001) return 0x01;   // the MPEG decoder's status
    return 0;
}

void Dsb2Unit::Write(std::uint32_t address, std::uint8_t value) {
    address &= 0xFFFFFF;
    if (address >= 0xF00000 && address < 0xF20000) {
        ram_[address - 0xF00000] = value;
    } else if (address == 0xC00001) {
        uart_.DataWrite(value);
    } else if (address == 0xC00003) {
        uart_.ControlWrite(value);
        UpdateIrq();
    } else if (address == 0xE00003) {
        FifoWrite(value);
    }
    // 0xD00001 (the ROM bank latch) only matters to boards with more than 16MB of MPEG ROM.
}

void Dsb2Unit::FifoWrite(std::uint8_t data) {
    switch (command_) {
        case Command::StartHi: start_ = (start_ & 0x00FFFFu) | (static_cast<std::uint32_t>(data) << 16); command_ = Command::StartMid; break;
        case Command::StartMid: start_ = (start_ & 0xFF00FFu) | (static_cast<std::uint32_t>(data) << 8); command_ = Command::StartLo; break;
        case Command::StartLo:
            start_ = (start_ & 0xFFFF00u) | data;
            // A start address written while a stream plays is where the stream goes back to at its end.
            Trace(playing_ ? "loopstart" : "start", start_);
            if (playing_) {
                lp_start_ = start_ & 0xFFFFFF;
                loop_ = true;
            } else {
                mp_start_ = start_;
            }
            command_ = Command::Idle;
            break;
        case Command::EndHi: end_ = (end_ & 0x00FFFFu) | (static_cast<std::uint32_t>(data) << 16); command_ = Command::EndMid; break;
        case Command::EndMid: end_ = (end_ & 0xFF00FFu) | (static_cast<std::uint32_t>(data) << 8); command_ = Command::EndLo; break;
        case Command::EndLo:
            end_ = (end_ & 0xFFFF00u) | data;
            mp_end_ = end_;
            Trace("end", end_);
            command_ = Command::Idle;
            break;
        case Command::GainValue:
            Trace("gain", pending_gain_, data);
            gain_[(pending_gain_ >> 4) & 1][pending_gain_ & 7] = data;
            command_ = Command::Idle;
            break;
        case Command::Idle:
        default:
            // A gain register: 0xA0-0xA7 (right output) and 0xB0-0xB7 (left output) take one value byte.
            if ((data & 0xF8) == 0xA0 || (data & 0xF8) == 0xB0) {
                pending_gain_ = data;
                command_ = Command::GainValue;
                break;
            }
            // The low bit of an opcode is the number of the MPEG player; it is not part of the address.
            if ((data & 0xFE) == 0x14) command_ = Command::StartHi;
            if ((data & 0xFE) == 0x24) command_ = Command::EndHi;
            if ((data & 0xFE) == 0x74) {
                player_ = data & 1;
                const std::uint32_t romBytes = static_cast<std::uint32_t>(mpeg_rom_.size());
                const std::uint32_t start = mp_start_ & 0xFFFFFF;
                const std::uint32_t end = mp_end_ & 0xFFFFFF;
                // A play window outside the ROM, or one that ends before it starts, is refused.
                if (start >= romBytes || end > romBytes || end <= start) {
                    playing_ = false;
                    output_.audio_pos = output_.audio_avail = 0;
                } else {
                    mp_start_ = start;
                    mp_end_ = end;
                    mp_pos_ = static_cast<int>(mp_start_ * 8);
                    loop_ = false;
                    playing_ = true;
                    Trace("play", start, end);
                }
            }
            if ((data & 0xFE) == 0x84) {
                Trace("stop");
                playing_ = false;
                output_.audio_pos = output_.audio_avail = 0;
            }
            break;
    }
}

void Dsb2Unit::RunCpuTo(std::uint64_t boardCycles) {
    const std::uint64_t target = boardCycles * kCpuHz / kBoardHz;
    while (cpu_cycles_ < target) {
        const std::uint64_t nextTimer = (timer_ticks_ + 1) * (kCpuHz / 1000);
        const std::uint64_t stop = std::min(target, nextTimer);
        if (stop > cpu_cycles_) {
            cpu_->Execute(stop - cpu_cycles_);
            // A 68000 that has stopped consumes no cycles: the time passes all the same.
            const std::uint64_t consumed = cpu_->CyclesConsumedThisCall();
            cpu_cycles_ += consumed != 0 ? consumed : stop - cpu_cycles_;
        }
        if (cpu_cycles_ >= nextTimer) {
            ++timer_ticks_;
            irq2_pending_ = true;
            UpdateIrq();
        }
    }
}

bool Dsb2Unit::NextSample(float& left, float& right) {
    for (;;) {
        if (output_.audio_pos < output_.audio_avail) {
            float l = 0.0f, r = 0.0f;
            TakeFromBuffer(output_, 0x7F, 0, l, r);
            // Each output is the sum of the stream's two channels with the gains of the playing player; of the two speaker pairs the
            // louder gain counts, because the output here is a single stereo pair.
            auto gain = [this](int output, int input) {
                const int reg = player_ * 2 + input;
                return std::max(gain_[output][reg], gain_[output][reg + 4]) / 255.0f;
            };
            left = gain(1, 0) * l + gain(1, 1) * r;
            right = gain(0, 0) * l + gain(0, 1) * r;
            return true;
        }
        if (!playing_) return false;
        int sampleRate = 0, channels = 0;
        const bool ok = output_.decoder.decode_buffer(mp_pos_, static_cast<int>(mp_end_ * 8), output_.buffer.data(), output_.audio_avail,
                                                      sampleRate, channels);
        if (ok) {
            if (sampleRate != last_rate_ || channels != last_channels_) {
                Trace("format", static_cast<std::uint32_t>(sampleRate), static_cast<std::uint32_t>(channels));
                last_rate_ = sampleRate;
                last_channels_ = channels;
            }
            output_.audio_pos = 0;
        } else if (loop_ && lp_start_ < mp_end_) {
            // The end of the stream: the firmware has set a loop start while the stream played, and the decoder goes back to it.
            // A stream that cannot be decoded from its loop start is dropped, to stop a loop on nothing.
            Trace("loopback", static_cast<std::uint32_t>(mp_pos_) / 8, lp_start_);
            if (static_cast<std::uint32_t>(mp_pos_) == lp_start_ * 8) playing_ = false;
            mp_pos_ = static_cast<int>(lp_start_ * 8);
        } else {
            Trace("streamend", static_cast<std::uint32_t>(mp_pos_) / 8, mp_end_);
            playing_ = false;
        }
    }
}
