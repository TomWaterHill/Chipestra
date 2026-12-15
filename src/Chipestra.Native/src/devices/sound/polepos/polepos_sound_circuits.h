// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include <array>
#include <cstdint>
#include <vector>

// The analog sound circuits of Namco's Pole Position board, ported from MAME (tag mame0289):
//   src/mame/namco/polepos_a.cpp  (license:BSD-3-Clause, copyright-holders:Derrick Renaud)
//   src/devices/sound/disc_*.hxx  (the discrete nodes the board's circuit is built from; Derrick Renaud)
// See THIRD-PARTY-NOTICES.md.

namespace polepos_circuits {

// A second order filter section (bilinear transform with pre-warping), as the board's op-amp stages and MAME's discrete
// nodes compute it.
struct Filter2 {
    double a1 = 0, a2 = 0, b0 = 0, b1 = 0, b2 = 0;
    double x0 = 0, x1 = 0, x2 = 0, y0 = 0, y1 = 0, y2 = 0;
    enum class Type { LowPass, HighPass, BandPass };
    void Setup(Type type, double fc, double damp, double gain, double sampleRate);
    void Reset() { x0 = x1 = x2 = y0 = y1 = y2 = 0; }
};

// Engine sound: the device at the car-sound latches (A200/A300). A ROM of 8 waveforms of 2 KB is read at a rate set by the
// two latches and passed through three op-amp filters. Output rate 24 kHz.
class EngineSound {
public:
    static constexpr std::uint32_t kOutputRate = 24000;
    EngineSound(std::vector<std::uint8_t> rom, std::uint32_t clockHz);
    void Reset();
    void WriteLsb(std::uint8_t data);
    void WriteMsb(std::uint8_t data);
    // The engine latch's clear input (the board's sound enable): low clears both registers.
    void Clson(bool state);
    // Appends `samples` output samples.
    void Render(std::uint64_t samples, std::vector<float>& out);

private:
    std::vector<std::uint8_t> rom_;
    std::uint32_t clockHz_;
    std::uint32_t position_ = 0;
    std::uint8_t sampleMsb_ = 0;
    std::uint8_t sampleLsb_ = 0;
    bool enabled_ = false;
    std::array<Filter2, 3> filters_;
};

// The circuit on the outputs of the 54XX (three noise channels, each a 4-bit resistor ladder into an op-amp band-pass
// stage) and of the 52XX (a 4-bit ladder into a high-pass and a low-pass). Runs at the discrete sound rate (48 kHz).
class DiscreteCircuit {
public:
    static constexpr std::uint32_t kRate = 48000;
    // The same chips on different boards: the stage values and the mixer of each board's discrete circuit.
    enum class Variant { PolePosition, Bosconian, Galaga };
    explicit DiscreteCircuit(Variant variant = Variant::PolePosition);
    void Reset();
    // 54XX output 0..2 and 52XX P output (as the chips write them).
    void Write54xx(int output, std::uint8_t value) { data54_[output] = value & 0x0f; }
    void Write52xx(std::uint8_t value) { data52_ = value & 0x0f; }
    // Steps one sample; out[0..3] are the three 54XX channels (stage 1: output 2, stage 2: output 1, stage 3: output 0) and
    // the 52XX channel, in volts around the reference, scaled as MAME's discrete output (full scale 1.0 = 32768).
    void Step(std::array<float, 4>& out);

private:
    struct OpAmpBandPass {
        double rTotal = 0, rF = 0, gain = 0, vRef = 0, vP = 0, vN = 0, r1_ = 0;
        Filter2 fc_;
        void Setup(double r1, double r3, double rF_, double c1, double c2, double vRef_, double vP_, double vN_, double sampleRate);
        double Step(double in);
    };
    static std::array<double, 16> LadderTable(const double r[4], double vOn);

    std::array<std::uint8_t, 3> data54_{};
    std::uint8_t data52_ = 0;
    Variant variant_ = Variant::PolePosition;
    std::array<float, 4> out_gain_{};
    std::array<double, 16> table54_{};
    std::array<double, 16> table52_{};
    std::array<OpAmpBandPass, 3> band_;
    Filter2 high52_, low52_;
};

}  // namespace polepos_circuits
