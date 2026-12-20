// license:BSD-3-Clause
// copyright-holders:R. Belmont
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/c140.cpp, c140.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#include "c140_device_adapter.h"

#include <algorithm>
#include <cstdlib>

namespace {
constexpr float kSampleScale = 1.0f / 4096.0f;  // MAME's stream output is scaled by 32768 / 8
}  // namespace

C140DeviceAdapter::C140DeviceAdapter(Type type, std::uint32_t clockHz) : type_(type), clock_(clockHz) {
    if (type_ == Type::C219) {
        // The 11-bit mu-law table of the 219 (the same as the C352's).
        int j = 0;
        for (int i = 0; i < 128; ++i) {
            pcmtbl_[i] = static_cast<std::int16_t>(j << 5);
            if (i < 16) j += 1;
            else if (i < 24) j += 2;
            else if (i < 48) j += 4;
            else if (i < 100) j += 8;
            else j += 16;
        }
        for (int i = 0; i < 128; ++i) pcmtbl_[i + 128] = static_cast<std::int16_t>((~pcmtbl_[i]) & 0xffe0);
    } else {
        // The C140's compressed 12-bit table.
        for (int i = 0; i < 256; ++i) {
            const int j = static_cast<std::int8_t>(i);
            const std::int8_t s1 = static_cast<std::int8_t>(j & 7);
            const std::int8_t s2 = static_cast<std::int8_t>(std::abs(j >> 3) & 31);
            int value = (0x80 << s1) & 0xff00;
            value += s2 << (s1 ? s1 + 3 : 4);
            if (j < 0) value = -value;
            pcmtbl_[i] = static_cast<std::int16_t>(value);
        }
    }
    Reset();
}

void C140DeviceAdapter::Reset() {
    reg_.fill(0);
    voices_.fill(Voice{});
    lfsr_ = 0x1234;
    timer_active_ = false;
    timer_remaining_ = 0;
    int1_asserted_ = false;
}

std::uint16_t C140DeviceAdapter::ReadRomWord(std::uint32_t offset) const {
    // The wiring of the voice ROMs on the Namco System 2 / System 21 sound board: MD4-MD11 (the high byte) come from
    // voice ROM 1 or 2 (address bit 21 selects), MD0-MD3 (the high nibble of the low byte) from voice ROM 0's low or high
    // nibble (address bit 19 selects the nibble, bit 20 enables it).
    if (rom_.empty()) return 0;
    if (rom_layout_ == RomLayout::Namcos21) {
        const std::uint32_t index = ((offset & 0x300000) >> 1) | (offset & 0x7ffff);
        return index < rom_.size() ? rom_[index] : static_cast<std::uint16_t>(0);
    }
    offset &= 0x3fffff;
    const std::uint32_t romsel = (offset >> 21) & 1;
    const bool lsbEnable = ((~offset >> 20) & 1) != 0;
    const bool lsbSwap = ((~offset >> 19) & 1) != 0;
    const std::uint32_t low = offset & 0x7ffff;
    const std::uint32_t highIndex = (romsel << 19) | low;
    std::uint16_t result = highIndex < rom_.size() ? static_cast<std::uint16_t>(rom_[highIndex] & 0xff00) : 0;
    if (lsbEnable && low < rom_.size()) {
        std::uint8_t lsb = static_cast<std::uint8_t>(rom_[low] & 0xff);
        if (lsbSwap) lsb = static_cast<std::uint8_t>(lsb << 4);
        result = static_cast<std::uint16_t>(result | (lsb & 0xf0));
    }
    return result;
}

std::uint8_t C140DeviceAdapter::ReadRomByte(std::uint32_t byteAddress) const {
    // The 219 reads bytes of a plain big-endian ROM image.
    if (external_bytes_ != nullptr) return byteAddress < external_size_ ? external_bytes_[byteAddress] : std::uint8_t{0};
    const std::uint32_t word = byteAddress >> 1;
    if (word >= rom_.size()) return 0;
    return (byteAddress & 1) != 0 ? static_cast<std::uint8_t>(rom_[word] & 0xff) : static_cast<std::uint8_t>(rom_[word] >> 8);
}

std::int32_t C140DeviceAdapter::FindSample(std::int32_t address, std::int32_t bank, std::uint32_t voice) const {
    address = (bank << 16) + address;
    if (type_ == Type::C219) {
        static constexpr std::int16_t kBanks[4] = {0x1f7, 0x1f1, 0x1f3, 0x1f5};
        return ((reg_[kBanks[voice / 4]] & 0x3) * 0x20000) + address;
    }
    return address;
}

std::uint32_t C140DeviceAdapter::VoiceVolumeLeft(std::uint32_t voice) const {
    return (static_cast<std::uint32_t>(reg_[voice * 16 + 1]) * 32) / kMaxVoices;
}

std::uint32_t C140DeviceAdapter::VoiceVolumeRight(std::uint32_t voice) const {
    return (static_cast<std::uint32_t>(reg_[voice * 16 + 0]) * 32) / kMaxVoices;
}

std::size_t C140DeviceAdapter::Render(std::uint64_t samples, std::vector<std::vector<float>>& voiceSamples) {
    const std::uint32_t count = VoiceCount();
    // The C140 (and 219) pitch step: frequency * ((clock) * 2 / sample rate), and the sample rate is the clock.
    const float pbase = 2.0f;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::vector<float>& out = voiceSamples[i];
        const std::size_t first = out.size();
        out.resize(first + samples, 0.0f);
        Voice& v = voices_[i];
        if (!v.key) continue;
        const std::uint8_t* vreg = &reg_[i * 16];
        const std::uint16_t frequency = static_cast<std::uint16_t>((vreg[2] << 8) | vreg[3]);
        if (frequency == 0) continue;
        const int delta = static_cast<int>(static_cast<float>(frequency) * pbase);
        const int st = v.sample_start;
        const int ed = v.sample_end;
        const int sz = ed - st;
        const int sampleData = FindSample(st, v.bank, i);
        int offset = v.ptoffset;
        int pos = v.pos;
        std::int32_t lastdt = v.lastdt;
        std::int32_t prevdt = v.prevdt;
        std::int32_t dltdt = v.dltdt;
        const bool c219 = type_ == Type::C219;
        for (std::uint64_t j = 0; j < samples; ++j) {
            offset += delta;
            const int cnt = (offset >> 16) & 0x7fff;
            offset &= 0xffff;
            pos += cnt;
            if (pos >= sz) {
                if (Looped(v) || (c219 && Noise(v))) {
                    pos = v.sample_loop - st;
                } else {
                    v.key = 0;
                    break;
                }
            }
            const int shift = (c219 && Noise(v)) ? 8 : (c219 ? 3 : 4);
            if (cnt) {
                prevdt = lastdt;
                if (c219) {
                    if (Noise(v)) {
                        lfsr_ = static_cast<std::uint16_t>((lfsr_ >> 1) ^ ((-(lfsr_ & 1)) & 0xfff6));
                        lastdt = static_cast<std::int16_t>(lfsr_);
                    } else {
                        lastdt = static_cast<std::int8_t>(ReadRomByte(static_cast<std::uint32_t>(sampleData + pos)));
                        if (Mulaw(v)) lastdt = pcmtbl_[lastdt & 0xff] >> 5;
                        else lastdt <<= 3;
                    }
                    if (InvertSign(v)) lastdt = -lastdt;
                } else {
                    const std::uint16_t sample = static_cast<std::uint16_t>(ReadRomWord(static_cast<std::uint32_t>(sampleData + pos)) & 0xfff0);
                    lastdt = (Mulaw(v) ? static_cast<std::int32_t>(pcmtbl_[(sample >> 8) & 0xff]) : static_cast<std::int32_t>(static_cast<std::int16_t>(sample))) >> 4;
                }
                dltdt = lastdt - prevdt;
            }
            const std::int32_t dt = ((dltdt * offset) >> 16) + prevdt;
            // Left and right output of MAME are (dt * volume) >> (5 + shift); the volume is applied by routing.
            out[first + j] = static_cast<float>(dt) * kSampleScale / static_cast<float>(1 << (5 + shift));
            if (c219 && InvertLeftOut(v)) {
                // The inverted left output of the 219 has no counterpart in mono routing.
            }
        }
        v.ptoffset = offset;
        v.pos = pos;
        v.lastdt = lastdt;
        v.prevdt = prevdt;
        v.dltdt = dltdt;
    }
    return static_cast<std::size_t>(samples);
}

std::uint8_t C140DeviceAdapter::KeyOnStatus(std::uint16_t offset) const {
    const Voice& v = voices_[offset >> 4];
    return static_cast<std::uint8_t>((v.key ? 0x40 : 0x00) | (reg_[offset] & 0x3f));
}

std::uint8_t C140DeviceAdapter::Read8(std::uint16_t offset) {
    offset &= 0x1ff;
    std::uint8_t data = reg_[offset];
    if (type_ == Type::C219) {
        if ((offset & 0xf) == 0x5 && offset < 0x100) data = KeyOnStatus(offset);
        return data;
    }
    if ((offset & 0xf) == 0x5 && offset < 0x180) {
        data = KeyOnStatus(offset);
    } else if (offset == 0x1f8) {
        data = static_cast<std::uint8_t>(data + 1);
    }
    return data;
}

void C140DeviceAdapter::Write8(std::uint16_t offset, std::uint8_t data) {
    offset &= 0x1ff;
    if (type_ == Type::C219) {
        if (offset >= 0x1f8 && (offset & 1) != 0) offset = static_cast<std::uint16_t>(offset - 8);
        reg_[offset] = data;
        if (offset < 0x100 && (offset & 0xf) == 0x5) {
            Voice& v = voices_[offset >> 4];
            if (data & 0x80) {
                const std::uint8_t* vreg = &reg_[offset & 0x1f0];
                v.key = 1;
                v.ptoffset = 0;
                v.pos = 0;
                v.lastdt = 0;
                v.prevdt = 0;
                v.dltdt = 0;
                v.bank = vreg[4];
                v.mode = data;
                v.sample_loop = ((vreg[10] << 8) | vreg[11]) << 1;
                v.sample_start = ((vreg[6] << 8) | vreg[7]) << 1;
                v.sample_end = ((vreg[8] << 8) | vreg[9]) << 1;
            } else {
                v.key = 0;
            }
        }
        return;
    }
    reg_[offset] = data;
    if (offset < 0x180) {
        Voice& v = voices_[offset >> 4];
        if ((offset & 0xf) == 0x5) {
            if ((data & 0x80) || ((data & 0x40) && v.key)) {
                const std::uint8_t* vreg = &reg_[offset & 0x1f0];
                v.key = 1;
                v.ptoffset = 0;
                v.pos = 0;
                v.lastdt = 0;
                v.prevdt = 0;
                v.dltdt = 0;
                v.bank = vreg[4];
                v.mode = data;
                v.sample_loop = (vreg[10] << 8) | vreg[11];
                v.sample_start = (vreg[6] << 8) | vreg[7];
                v.sample_end = (vreg[8] << 8) | vreg[9];
            } else {
                v.key = 0;
            }
        }
        return;
    }
    switch (offset) {
    case 0x1fa:  // set the INT1 timer
        int1_asserted_ = false;
        if ((reg_[0x1fe] & 1) != 0) {
            timer_active_ = true;
            timer_remaining_ = static_cast<std::uint64_t>(reg_[0x1f8] + 1) * 2;
        }
        break;
    case 0x1fe:  // enable the INT1 timer
        if ((data & 1) != 0) {
            // The first interrupt comes immediately if no timer is running.
            if (!timer_active_) int1_asserted_ = true;
        } else {
            int1_asserted_ = false;
            timer_active_ = false;
        }
        break;
    default:
        break;
    }
}

void C140DeviceAdapter::AdvanceTimer(std::uint64_t clocks) {
    if (!timer_active_) return;
    if (clocks >= timer_remaining_) {
        timer_active_ = false;
        timer_remaining_ = 0;
        int1_asserted_ = true;
    } else {
        timer_remaining_ -= clocks;
    }
}
