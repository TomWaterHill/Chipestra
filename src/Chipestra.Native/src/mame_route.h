// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Derives a channel's RoutingGain and Pan from the values of a MAME driver:
//
//   MAME:   chip output --add_route(output, speaker, route gain)--> speaker
//   here:   a Machine states the route (gain, speaker) and the scale between MAME's chip output and the channel's raw
//           samples; the helper returns the RoutingGain and Pan that give each speaker exactly what MAME gives it.
//
// The Mixer's pan law is linear: left = raw * Gain * RoutingGain * (1 - Pan) / 2 and right = raw * Gain * RoutingGain *
// (1 + Pan) / 2, so a centred channel reaches each speaker at half of RoutingGain. A MAME mono route reaches both speakers
// of a stereo host at the full route gain. To give the left speaker wL * raw and the right speaker wR * raw:
//     RoutingGain = wL + wR        Pan = (wR - wL) / (wL + wR)
// A mono route g to both speakers is wL = wR = g * chipScale: RoutingGain = 2 * g * chipScale at Pan 0. A route to one
// speaker only (wR = 0) is RoutingGain = g * chipScale at Pan -1.

namespace mame_route {

enum class Speaker { Left, Right, Both };

// One add_route(): the route gain and the speaker(s) it reaches.
struct Route {
    float gain;
    Speaker speaker;
};

// The result for a channel: the RoutingGain and the Pan to give it.
struct Routed {
    float gain;
    float pan;
};

// Weights (the amount of raw the left and the right speaker receive) to RoutingGain and Pan.
constexpr Routed FromWeights(float left, float right) {
    const float sum = left + right;
    return {sum, sum > 0.0f ? (right - left) / sum : 0.0f};
}

// A route, the chip's scale (MAME output of the channel at full volume for a raw sample of 1.0) and the channel's volume
// as a fraction of full (the chip's volume register / its maximum).
constexpr Routed FromRoute(Route route, float chipScale, float volume = 1.0f) {
    const float w = route.gain * chipScale * volume;
    return FromWeights(route.speaker == Speaker::Right ? 0.0f : w, route.speaker == Speaker::Left ? 0.0f : w);
}

// A chip with a left and a right output that go to the left and the right speaker (add_route(0, speaker, gainL) and
// add_route(1, speaker, gainR)), each output with its own volume fraction.
constexpr Routed FromStereoRoutes(float gainLeft, float gainRight, float chipScale, float volumeLeft, float volumeRight) {
    return FromWeights(gainLeft * chipScale * volumeLeft, gainRight * chipScale * volumeRight);
}

// Namco's 8-voice sound generators (15XX, CUS30, the Pole Position WSG): MAME adds wave * volume / MIX_RES for each voice,
// with wave -8..7, volume 0..15 and MIX_RES = 128 * 8. The adapters give wave / 8 and the Machine applies volume / 15,
// so the scale between the two is 8 * 15 / MIX_RES.
inline constexpr float kNamco8VoiceScale = 8.0f * 15.0f / (128.0f * 8.0f);

}  // namespace mame_route
