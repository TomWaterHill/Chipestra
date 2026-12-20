// license:BSD-3-Clause
// copyright-holders:R. Belmont, superctr
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/c352.cpp, c352.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#include "c352_device_adapter.h"

#include <utility>

namespace {
constexpr float kSampleScale = 1.0f / 32768.0f;
}

C352DeviceAdapter::C352DeviceAdapter(std::uint32_t clockHz, std::uint32_t divider) : clock_(clockHz), divider_(divider) {
    // generate mulaw table (output similar to Namco's VC emulator)
    int j = 0;
    for (int i = 0; i < 128; i++) {
        mulaw_[i] = static_cast<std::int16_t>(j << 5);
        if (i < 16)
            j += 1;
        else if (i < 24)
            j += 2;
        else if (i < 48)
            j += 4;
        else if (i < 100)
            j += 8;
        else
            j += 16;
    }
    for (int i = 0; i < 128; i++) mulaw_[i + 128] = static_cast<std::int16_t>((~mulaw_[i]) & 0xffe0);
    Reset();
}

void C352DeviceAdapter::Reset() {
    for (Voice& v : voices_) v = Voice{};
    random_ = 0x1234;
    control_ = 0;
}

bool C352DeviceAdapter::VoicePhaseInverted(std::uint32_t voice, std::uint32_t output) const {
    const std::uint16_t flags = voices_[voice].flags;
    switch (output) {
        case 0: return (flags & kFlagPhaseFl) != 0;
        case 1: return (flags & kFlagPhaseFr) != 0;
        case 2: return (flags & kFlagPhaseRl) != 0;
        default: return (flags & kFlagPhaseFr) != 0;  // the original uses the front-right bit for the rear right output too
    }
}

std::uint16_t C352DeviceAdapter::RegisterValue(const Voice& v, std::uint32_t index) {
    switch (index) {
        case 0: return v.vol_f;
        case 1: return v.vol_r;
        case 2: return v.freq;
        case 3: return v.flags;
        case 4: return v.wave_bank;
        case 5: return v.wave_start;
        case 6: return v.wave_end;
        default: return v.wave_loop;
    }
}

void C352DeviceAdapter::SetRegisterValue(Voice& v, std::uint32_t index, std::uint16_t value) {
    switch (index) {
        case 0: v.vol_f = value; break;
        case 1: v.vol_r = value; break;
        case 2: v.freq = value; break;
        case 3: v.flags = value; break;
        case 4: v.wave_bank = value; break;
        case 5: v.wave_start = value; break;
        case 6: v.wave_end = value; break;
        default: v.wave_loop = value; break;
    }
}

std::uint16_t C352DeviceAdapter::VoiceRegister(std::uint32_t voice, std::uint32_t index) const {
    return RegisterValue(voices_[voice], index & 7);
}

std::uint16_t C352DeviceAdapter::Read(std::uint32_t offset) const {
    if (offset < 0x100) return RegisterValue(voices_[offset / 8], offset % 8);
    if (offset == 0x200) return control_;
    return 0;
}

void C352DeviceAdapter::Write(std::uint32_t offset, std::uint16_t data, std::uint16_t memMask) {
    if (offset < 0x100) {
        Voice& v = voices_[offset / 8];
        std::uint16_t newval = RegisterValue(v, offset % 8);
        newval = static_cast<std::uint16_t>((newval & ~memMask) | (data & memMask));
        SetRegisterValue(v, offset % 8, newval);
    } else if (offset == 0x200) {
        control_ = static_cast<std::uint16_t>((control_ & ~memMask) | (data & memMask));
    } else if (offset == 0x202) {  // execute keyons/keyoffs
        if (memMask != 0xffff) return;  // 16 bit only?
        for (Voice& v : voices_) {
            if (v.flags & kFlagKeyOn) {
                v.pos = (static_cast<std::uint32_t>(v.wave_bank) << 16) | v.wave_start;

                v.sample = 0;
                v.last_sample = 0;
                v.counter = 0xffff;

                v.flags |= kFlagBusy;
                v.flags = static_cast<std::uint16_t>(v.flags & ~(kFlagKeyOn | kFlagLoopHist));

                v.curr_vol[0] = v.curr_vol[1] = 0;
                v.curr_vol[2] = v.curr_vol[3] = 0;
            }
            if (v.flags & kFlagKeyOff) {
                v.flags = static_cast<std::uint16_t>(v.flags & ~(kFlagBusy | kFlagKeyOff));
                v.counter = 0xffff;
            }
        }
    }
}

void C352DeviceAdapter::FetchSample(Voice& v) {
    v.last_sample = v.sample;

    if (v.flags & kFlagNoise) {
        random_ = static_cast<std::uint16_t>((random_ >> 1) ^ ((-(random_ & 1)) & 0xfff6));
        v.sample = static_cast<std::int16_t>(random_);
    } else {
        const std::int8_t s = static_cast<std::int8_t>(RomByte(v.pos));

        if (v.flags & kFlagMulaw)
            v.sample = mulaw_[static_cast<std::uint8_t>(s)];
        else
            v.sample = static_cast<std::int16_t>(s << 8);

        const std::uint16_t pos = static_cast<std::uint16_t>(v.pos & 0xffff);

        if ((v.flags & kFlagLoop) && (v.flags & kFlagReverse)) {
            // backwards>forwards
            if ((v.flags & kFlagLDir) && pos == v.wave_loop)
                v.flags = static_cast<std::uint16_t>(v.flags & ~kFlagLDir);
            // forwards>backwards
            else if (!(v.flags & kFlagLDir) && pos == v.wave_end)
                v.flags |= kFlagLDir;

            v.pos += (v.flags & kFlagLDir) ? static_cast<std::uint32_t>(-1) : 1u;
        } else if (pos == v.wave_end) {
            if ((v.flags & kFlagLink) && (v.flags & kFlagLoop)) {
                v.pos = (static_cast<std::uint32_t>(v.wave_start) << 16) | v.wave_loop;
                v.flags |= kFlagLoopHist;
            } else if (v.flags & kFlagLoop) {
                v.pos = (v.pos & 0xff0000) | v.wave_loop;
                v.flags |= kFlagLoopHist;
            } else {
                v.flags |= kFlagKeyOff;
                v.flags = static_cast<std::uint16_t>(v.flags & ~kFlagBusy);
                v.sample = 0;
            }
        } else {
            v.pos += (v.flags & kFlagReverse) ? static_cast<std::uint32_t>(-1) : 1u;
        }
    }
}

void C352DeviceAdapter::RampVolume(Voice& v, int ch, std::uint8_t val) {
    const std::int16_t volDelta = static_cast<std::int16_t>(v.curr_vol[ch] - val);
    if (volDelta != 0) v.curr_vol[ch] = static_cast<std::uint8_t>(v.curr_vol[ch] + ((volDelta > 0) ? -1 : 1));
}

std::size_t C352DeviceAdapter::Render(std::uint64_t samples, std::vector<std::vector<float>>& voiceSamples) {
    for (std::uint32_t i = 0; i < kVoices; ++i) {
        std::vector<float>& out = voiceSamples[i];
        const std::size_t first = out.size();
        out.resize(first + samples, 0.0f);
        Voice& v = voices_[i];
        if (!(v.flags & kFlagBusy)) continue;
        for (std::uint64_t j = 0; j < samples; ++j) {
            if (!(v.flags & kFlagBusy)) break;
            std::int16_t s = 0;
            const std::int32_t nextCounter = static_cast<std::int32_t>(v.counter) + v.freq;

            if (nextCounter & 0x10000) FetchSample(v);

            if ((nextCounter ^ static_cast<std::int32_t>(v.counter)) & 0x18000) {
                RampVolume(v, 0, static_cast<std::uint8_t>(v.vol_f >> 8));
                RampVolume(v, 1, static_cast<std::uint8_t>(v.vol_f & 0xff));
                RampVolume(v, 2, static_cast<std::uint8_t>(v.vol_r >> 8));
                RampVolume(v, 3, static_cast<std::uint8_t>(v.vol_r & 0xff));
            }

            v.counter = static_cast<std::uint32_t>(nextCounter) & 0xffff;

            s = v.sample;

            // Interpolate samples
            if ((v.flags & kFlagFilter) == 0)
                s = static_cast<std::int16_t>(v.last_sample + (static_cast<std::int32_t>(v.counter) * (v.sample - v.last_sample) >> 16));

            // The four output volumes are applied by routing; the original sums (s * volume) >> 8 over the voices and
            // then takes >> 3 of the sum against a full scale of 32768.
            out[first + j] = static_cast<float>(s) * kSampleScale / 8.0f;
        }
    }
    return static_cast<std::size_t>(samples);
}
