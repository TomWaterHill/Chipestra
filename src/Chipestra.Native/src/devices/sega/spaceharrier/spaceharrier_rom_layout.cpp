// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "devices/sega/spaceharrier/spaceharrier_rom_layout.h"

#include <algorithm>
#include <cstring>

namespace {

constexpr std::size_t kZ80RomSize = 0x8000;
constexpr std::size_t kPcmRegionSize = 0x10000;

void CopyResource(const MachineResources& resources, const char* logicalName, std::vector<std::uint8_t>& dest,
                  std::size_t offset) {
    const ResolvedResource* resource = resources.Find(logicalName);
    if (resource == nullptr || offset >= dest.size()) {
        return;
    }
    const std::size_t count = std::min(resource->Size(), dest.size() - offset);
    std::memcpy(dest.data() + offset, resource->Data(), count);
}

}  // namespace

SpaceHarrierSoundRoms AssembleSpaceHarrierSoundRoms(const MachineResources& resources) {
    SpaceHarrierSoundRoms roms;
    roms.Z80Program.assign(kZ80RomSize, 0xFF);
    roms.SegaPcmSamples.assign(kPcmRegionSize, 0xFF);
    CopyResource(resources, "soundcpu0", roms.Z80Program, 0x0000);
    CopyResource(resources, "soundcpu1", roms.Z80Program, 0x4000);
    CopyResource(resources, "pcm1", roms.SegaPcmSamples, 0x0000);
    CopyResource(resources, "pcm2", roms.SegaPcmSamples, 0x8000);
    return roms;
}
