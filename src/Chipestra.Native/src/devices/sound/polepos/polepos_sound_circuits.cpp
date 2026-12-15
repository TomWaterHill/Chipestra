// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "polepos_sound_circuits.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace polepos_circuits {
namespace {
// The filter coefficients are designed at the sample rate of the whole sound system (48 kHz), as the board's circuit
// model does, also for the 24 kHz engine stream.
constexpr double kDesignRate = 48000.0;

double Parallel(double a, double b) { return 1.0 / (1.0 / a + 1.0 / b); }

constexpr double kEngineR166 = 1000.0;
constexpr double kEngineR167 = 2200.0;
constexpr double kEngineR168 = 4700.0;
// Resistor values when shorted by the 4066 switch at 5V (all three taken from R166's value).
constexpr double kShunt = 1.0 / (1.0 / kEngineR166 + 1.0 / 250.0);
}  // namespace

void Filter2::Setup(Type type, double fc, double damp, double gain, double sampleRate) {
    const double twoOverT = 2.0 * sampleRate;
    const double twoOverTSquared = twoOverT * twoOverT;
    const double w = sampleRate * 2.0 * std::tan(std::numbers::pi * fc / sampleRate);
    const double wSquared = w * w;
    const double den = twoOverTSquared + damp * w * twoOverT + wSquared;
    a1 = 2.0 * (-twoOverTSquared + wSquared) / den;
    a2 = (twoOverTSquared - damp * w * twoOverT + wSquared) / den;
    switch (type) {
        case Type::LowPass:
            b0 = b2 = wSquared / den;
            b1 = 2.0 * b0;
            break;
        case Type::BandPass:
            b0 = damp * w * twoOverT / den;
            b1 = 0.0;
            b2 = -b0;
            break;
        case Type::HighPass:
            b0 = b2 = twoOverTSquared / den;
            b1 = -2.0 * b0;
            break;
    }
    b0 *= gain;
    b1 *= gain;
    b2 *= gain;
}

// ---- engine sound ----

EngineSound::EngineSound(std::vector<std::uint8_t> rom, std::uint32_t clockHz) : rom_(std::move(rom)), clockHz_(clockHz) {
    rom_.resize(0x4000, 0);
    // Op-amp multiple-feedback band-pass stages (R1 input resistor, R2 bias to ground, R3 feedback, C1 and C2).
    auto bandpass = [](Filter2& f, double r1, double r2, double r3, double c1, double c2) {
        double rIn = r1;
        double gain = 1.0;
        if (r2 != 0.0) {
            gain = r2 / (r1 + r2);
            rIn = 1.0 / (1.0 / r1 + 1.0 / r2);
        }
        const double fc = 1.0 / (2.0 * std::numbers::pi * std::sqrt(rIn * r3 * c1 * c2));
        const double d = (c1 + c2) / std::sqrt(r3 / rIn * c1 * c2);
        gain *= -r3 / rIn * c2 / (c1 + c2);
        f.Setup(Filter2::Type::BandPass, fc, d, gain, kDesignRate);
    };
    bandpass(filters_[0], 220e3, 33e3, 390e3, 0.01e-6, 0.01e-6);
    bandpass(filters_[1], 150e3, 22e3, 330e3, 0.0047e-6, 0.0047e-6);
    // The third is a high-pass because of its input capacitor.
    filters_[2].Setup(Filter2::Type::HighPass, 950.0, 1.0 / 0.707, 1.0, kDesignRate);
    Reset();
}

void EngineSound::Reset() {
    position_ = 0;
    sampleMsb_ = sampleLsb_ = 0;
    enabled_ = false;
    for (Filter2& f : filters_) f.Reset();
}

void EngineSound::WriteLsb(std::uint8_t data) {
    sampleLsb_ = data & 62;
    enabled_ = (data & 1) != 0;
}

void EngineSound::WriteMsb(std::uint8_t data) { sampleMsb_ = data & 63; }

void EngineSound::Clson(bool state) {
    if (!state) {
        WriteLsb(0);
        WriteMsb(0);
    }
}

void EngineSound::Render(std::uint64_t samples, std::vector<float>& out) {
    if (!enabled_) {
        out.insert(out.end(), static_cast<std::size_t>(samples), 0.0f);
        return;
    }
    static const double volumeTable[8] = {
        (kShunt + kShunt + kShunt + 2200) / 10000, (kShunt + kShunt + kEngineR166 + 2200) / 10000,
        (kShunt + kEngineR167 + kShunt + 2200) / 10000, (kShunt + kEngineR167 + kEngineR166 + 2200) / 10000,
        (kEngineR168 + kShunt + kShunt + 2200) / 10000, (kEngineR168 + kShunt + kEngineR166 + 2200) / 10000,
        (kEngineR168 + kEngineR167 + kShunt + 2200) / 10000, (kEngineR168 + kEngineR167 + kEngineR166 + 2200) / 10000};
    static const double rFiltOut[3] = {4.7e3, 7.5e3, 10e3};
    static const double rFiltTotal = 1.0 / (1.0 / 4.7e3 + 1.0 / 7.5e3 + 1.0 / 10e3);

    const std::uint32_t clock = (clockHz_ / 16) * ((static_cast<std::uint32_t>(sampleMsb_) + 1) * 64 + sampleLsb_ + 1) / (64 * 64);
    const std::uint32_t step = (clock << 12) / kOutputRate;
    const unsigned slot = (sampleMsb_ >> 3) & 7;
    const double volume = volumeTable[slot];
    const std::uint8_t* base = &rom_[static_cast<std::size_t>(slot) * 0x800];

    for (std::uint64_t i = 0; i < samples; ++i) {
        const double input = (3.4 / 255 * base[(position_ >> 12) & 0x7ff] - 2) * volume;
        double total = 0;
        for (int n = 0; n < 3; ++n) {
            Filter2& f = filters_[n];
            f.x0 = input;
            f.y0 = -f.a1 * f.y1 - f.a2 * f.y2 + f.b0 * f.x0 + f.b1 * f.x1 + f.b2 * f.x2;
            f.x2 = f.x1;
            f.x1 = f.x0;
            f.y2 = f.y1;
            f.y1 = f.y0;
            // The op-amp powered at 5V clips at 0V and 3.5V; around the 2V reference that is -2 and +1.5.
            if (f.y0 > 1.5) f.y0 = 1.5;
            if (f.y0 < -2) f.y0 = -2;
            total += f.y0 / rFiltOut[n];
        }
        total *= rFiltTotal / 2;
        out.push_back(static_cast<float>(total));
        position_ += step;
    }
}

// ---- 54XX / 52XX circuit ----

std::array<double, 16> DiscreteCircuit::LadderTable(const double r[4], double vOn) {
    std::array<double, 16> table{};
    double rTotal = 0;
    for (int bit = 0; bit < 4; ++bit) rTotal += 1.0 / r[bit];
    rTotal = 1.0 / rTotal;
    for (int i = 0; i < 16; ++i) {
        double iTotal = 0;
        for (int bit = 0; bit < 4; ++bit) {
            if ((i >> bit) & 1) iTotal += vOn / r[bit];
        }
        table[i] = iTotal * rTotal;
    }
    return table;
}

void DiscreteCircuit::OpAmpBandPass::Setup(double r1, double r3, double rF_, double c1, double c2, double vRef_, double vP_, double vN_, double sampleRate) {
    vRef = vRef_;
    vP = vP_ - 1.5;  // an op-amp output stays 1.5V below its positive rail
    vN = vN_;
    rF = rF_;
    rTotal = 1.0 / (1.0 / r1 + 1.0 / r3);
    const double fc = 1.0 / (2.0 * std::numbers::pi * std::sqrt(rTotal * rF * c1 * c2));
    const double d = (c1 + c2) / std::sqrt(rF / rTotal * c1 * c2);
    gain = -rF / rTotal * c2 / (c1 + c2);
    fc_ = Filter2{};
    fc_.Setup(Filter2::Type::BandPass, fc, d, 1.0, sampleRate);
    fc_.b0 *= gain;
    fc_.b1 *= gain;
    fc_.b2 *= gain;
}

double DiscreteCircuit::OpAmpBandPass::Step(double in) {
    // Millman of the input voltage against the reference through R1 only (the second input is unused).
    const double current = (in - vRef) / r1_;
    const double v = current * rTotal;
    double vOut = -fc_.a1 * fc_.y1 - fc_.a2 * fc_.y2 + fc_.b0 * v + fc_.b1 * fc_.x1 + fc_.b2 * fc_.x2 + vRef;
    fc_.x2 = fc_.x1;
    fc_.x1 = v;
    fc_.y2 = fc_.y1;
    if (vOut > vP) vOut = vP;
    if (vOut < vN) vOut = vN;
    fc_.y1 = vOut - vRef;
    return vOut;
}

DiscreteCircuit::DiscreteCircuit(Variant variant) : variant_(variant) {
    const double r54[4] = {47e3, 22e3, 10e3, 4.7e3};
    const double r52[4] = {100e3, 47e3, 22e3, 10e3};
    table54_ = LadderTable(r54, 4.0);
    table52_ = LadderTable(r52, 4.0);
    const double dac54 = 1.0 / (1.0 / 47e3 + 1.0 / 22e3 + 1.0 / 10e3 + 1.0 / 4.7e3);
    constexpr float kPolePositionGain = 32767.0f / 2.0f / 32768.0f;
    if (variant == Variant::PolePosition) {
        const double vref = 5.0 * (1e3 / (1.5e3 + 1e3));
        // Stage 1 (54XX R1 output): R121 22k, R125 12k, R122 120k, 2.2 nF.
        band_[0].Setup(dac54 + 22e3, 12e3, 120e3, 0.0022e-6, 0.0022e-6, vref, 5.0, 0.0, kRate);
        band_[0].r1_ = dac54 + 22e3;
        // Stage 2 (54XX O high nibble): R133 15k, R137 15k, R134 120k, 22 nF.
        band_[1].Setup(dac54 + 15e3, 15e3, 120e3, 0.022e-6, 0.022e-6, vref, 5.0, 0.0, kRate);
        band_[1].r1_ = dac54 + 15e3;
        // Stage 3 (54XX O low nibble): R139 22k, R143 22k, R140 180k, 47 nF.
        band_[2].Setup(dac54 + 22e3, 22e3, 180e3, 0.047e-6, 0.047e-6, vref, 5.0, 0.0, kRate);
        band_[2].r1_ = dac54 + 22e3;
        high52_.Setup(Filter2::Type::HighPass, 100.0, 1.0 / 0.3, 1.0, kRate);
        low52_.Setup(Filter2::Type::LowPass, 1200.0, 1.0 / 0.8, 1.0, kRate);
        out_gain_.fill(kPolePositionGain);
    } else {
        // Bosconian, Galaga and Xevious: the same three op-amp stages; the mixer after them differs.
        const double vref = 5.0 * (2.2e3 / (3.3e3 + 2.2e3));
        band_[0].Setup(dac54 + 100e3, 22e3, 220e3, 0.001e-6, 0.001e-6, vref, 5.0, 0.0, kRate);
        band_[0].r1_ = dac54 + 100e3;
        band_[1].Setup(dac54 + 47e3, 10e3, 150e3, 0.01e-6, 0.01e-6, vref, 5.0, 0.0, kRate);
        band_[1].r1_ = dac54 + 47e3;
        band_[2].Setup(dac54 + 150e3, 22e3, 470e3, 0.01e-6, 0.01e-6, vref, 5.0, 0.0, kRate);
        band_[2].r1_ = dac54 + 150e3;
        high52_.Setup(Filter2::Type::HighPass, 80.0, 1.0 / 0.3, 1.0, kRate);
        low52_.Setup(Filter2::Type::LowPass, 2400.0, 1.0 / 0.9, 1.0, kRate);
        // The op-amp mixer inverts: -rF / R of each stage (R 33k, 33k, 10k, rF 3.3k); the sign is dropped.
        const double stageWeight[3] = {3.3e3 / 33e3, 3.3e3 / 33e3, 3.3e3 / 10e3};
        // Bosconian adds the 52XX in a resistor mixer (10k, 10k, 1k to ground) and scales it by 462000; the other boards
        // scale the op-amp mixer output by 40800.
        const double scale = variant == Variant::Bosconian ? (1.0 / (1.0 / 10e3 + 1.0 / 10e3 + 1.0 / 1e3)) / 10e3 * 462000.0 / 32768.0
                                                           : 40800.0 / 32768.0;
        for (int n = 0; n < 3; ++n) out_gain_[n] = static_cast<float>(stageWeight[n] * scale);
        out_gain_[3] = static_cast<float>(0.25 * scale);
    }
    Reset();
}

void DiscreteCircuit::Reset() {
    data54_.fill(0);
    data52_ = 0;
    for (OpAmpBandPass& b : band_) b.fc_.Reset();
    high52_.Reset();
    low52_.Reset();
}

void DiscreteCircuit::Step(std::array<float, 4>& out) {
    const double vref = variant_ == Variant::PolePosition ? 5.0 * (1e3 / (1.5e3 + 1e3)) : 5.0 * (2.2e3 / (3.3e3 + 2.2e3));
    // The 54XX outputs 2, 1 and 0 feed the stages 1, 2 and 3.
    out[0] = static_cast<float>((band_[0].Step(table54_[data54_[2]]) - vref) * out_gain_[0]);
    out[1] = static_cast<float>((band_[1].Step(table54_[data54_[1]]) - vref) * out_gain_[1]);
    out[2] = static_cast<float>((band_[2].Step(table54_[data54_[0]]) - vref) * out_gain_[2]);

    const double in = table52_[data52_] - vref;
    high52_.y0 = -high52_.a1 * high52_.y1 - high52_.a2 * high52_.y2 + high52_.b0 * in + high52_.b1 * high52_.x1 + high52_.b2 * high52_.x2;
    high52_.x2 = high52_.x1;
    high52_.x1 = in;
    high52_.y2 = high52_.y1;
    high52_.y1 = high52_.y0;
    const double hp = high52_.y0;
    low52_.y0 = -low52_.a1 * low52_.y1 - low52_.a2 * low52_.y2 + low52_.b0 * hp + low52_.b1 * low52_.x1 + low52_.b2 * low52_.x2;
    low52_.x2 = low52_.x1;
    low52_.x1 = hp;
    low52_.y2 = low52_.y1;
    low52_.y1 = low52_.y0;
    if (variant_ == Variant::PolePosition) {
        double v = low52_.y0 * 0.5;
        const double maxV = 5.0 - 1.5 - vref;
        if (v < 0) v = 0;
        if (v > maxV) v = maxV;
        out[3] = static_cast<float>(v * out_gain_[3]);
    } else {
        out[3] = static_cast<float>(low52_.y0 * out_gain_[3]);
    }
}

}  // namespace polepos_circuits
