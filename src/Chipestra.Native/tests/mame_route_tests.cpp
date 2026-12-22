// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "mame_route_tests.h"

#include "devices/namco/cus60/namco_cus60_machine.h"
#include "devices/namco/mappy/namco_mappy_machine.h"
#include "devices/namco/system86/namco_system86_machine.h"
#include "devices/namco/tceptor/namco_tceptor_machine.h"
#include "mame_route.h"
#include "test_support.h"

#include <cmath>

namespace {
// What the Mixer's linear pan law gives each speaker for a raw sample of 1.0.
float LeftOf(const mame_route::Routed& r) { return r.gain * (1.0f - r.pan) * 0.5f; }
float RightOf(const mame_route::Routed& r) { return r.gain * (1.0f + r.pan) * 0.5f; }
bool Near(float a, float b) { return std::fabs(a - b) < 1e-6f; }
}  // namespace

void MameRouteGivesEachSpeakerTheMameWeight() {
    using namespace mame_route;
    const Routed both = FromRoute({0.5f, Speaker::Both}, 0.25f);
    Check(Near(LeftOf(both), 0.125f) && Near(RightOf(both), 0.125f), "a route to both speakers gives each speaker route x scale");
    Check(both.pan == 0.0f && Near(both.gain, 0.25f), "a route to both speakers is RoutingGain 2 x route x scale at Pan 0");

    const Routed left = FromRoute({0.5f, Speaker::Left}, 0.25f);
    Check(Near(LeftOf(left), 0.125f) && Near(RightOf(left), 0.0f) && left.pan == -1.0f, "a route to the left speaker only is Pan -1");
    const Routed right = FromRoute({0.5f, Speaker::Right}, 0.25f);
    Check(Near(RightOf(right), 0.125f) && Near(LeftOf(right), 0.0f) && right.pan == 1.0f, "a route to the right speaker only is Pan +1");

    const Routed stereo = FromStereoRoutes(0.4f, 0.4f, 0.1f, 1.0f, 0.5f);
    Check(Near(LeftOf(stereo), 0.04f) && Near(RightOf(stereo), 0.02f), "a stereo chip gives each speaker its own output times its volume");
    const Routed silent = FromStereoRoutes(0.4f, 0.4f, 0.1f, 0.0f, 0.0f);
    Check(silent.gain == 0.0f && silent.pan == 0.0f, "a silent chip gives gain 0 at Pan 0");
}

void NamcoBoardGainsFollowTheMameRouteValues() {
    // MAME's namco.cpp adds wave * volume / (128 * 8) per voice: 8 * 15 / 1024 at full volume.
    Check(Near(mame_route::kNamco8VoiceScale, 120.0f / 1024.0f), "the 8-voice Namco generators scale is 8 x 15 / 1024");
    const float perSpeaker = mame_route::kNamco8VoiceScale;
    Check(Near(NamcoMappyMachine::kRoutingGain * 0.5f, 1.0f * perSpeaker), "the 15XX boards give each speaker MAME's route 1.0");
    Check(Near(NamcoCus60Machine::kCus30RoutingGain * 0.5f, 1.0f * perSpeaker), "the CUS60 boards give each speaker MAME's route 1.0");
    Check(Near(NamcoSystem86Machine::kCus30RoutingGain * 0.5f, 0.50f * perSpeaker), "System 86 gives each speaker MAME's CUS30 route 0.50");
    Check(Near(NamcoSystem86Machine::kYm2151RoutingGain * 0.5f, 0.60f) && Near(NamcoSystem86Machine::kPcmRoutingGain * 0.5f, 1.0f),
          "System 86 gives each speaker MAME's YM2151 route 0.60 and sample player route 1.0");
    Check(Near(NamcoTceptorMachine::kCus30RoutingGain * 0.5f, 0.40f * perSpeaker), "Thunder Ceptor gives each speaker MAME's CUS30 route 0.40");
    Check(Near(NamcoTceptorMachine::kYm2151RoutingGain * 0.5f, 1.0f) && Near(NamcoTceptorMachine::kDacRoutingGain * 0.5f, 0.40f),
          "Thunder Ceptor gives each speaker MAME's YM2151 route 1.0 and DAC route 0.40");
}
