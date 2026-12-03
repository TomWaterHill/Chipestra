// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "resource_resolver.h"

#include <cstdint>
#include <vector>

// The two ROM images the Space Harrier sound board needs, assembled from
// individually resolved resources.
struct SpaceHarrierSoundRoms {
    std::vector<std::uint8_t> Z80Program;      // 0x8000 bytes: the Z80's ROM window (0x0000-0x7FFF)
    std::vector<std::uint8_t> SegaPcmSamples;  // 0x10000 bytes: the SegaPCM sample ROM region
};

// Maps a resolved MachineResources set onto the board's fixed socket layout:
//   "soundcpu0" -> Z80Program offset 0x0000 (16KB)
//   "soundcpu1" -> Z80Program offset 0x4000 (16KB)
//   "pcm1"      -> SegaPcmSamples offset 0x0000 (32KB)
//   "pcm2"      -> SegaPcmSamples offset 0x8000 (32KB)
// A resource absent from `resources` leaves its socket empty (0xFF).
SpaceHarrierSoundRoms AssembleSpaceHarrierSoundRoms(const MachineResources& resources);
