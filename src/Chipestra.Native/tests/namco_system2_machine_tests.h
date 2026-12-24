// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Namco System 2 sound hardware: the machine is registered, every listed track sounds, a request after another request
// gives the same output as a fresh machine, and the writes to the YM2151 and to the C140 match recordings of the original
// games. The real-ROM checks skip when CHIPESTRA_ROM_ROOT is not set.

void NamcoSystem2MachineIsRegistered();
void NamcoSystem2RealRomEveryListedTrackSounds();
void NamcoSystem2RealRomEffectsSoundThroughTheC140();
void NamcoSystem2RealRomSwitchingSongsMatchesAFreshMachine();
void NamcoSystem2MatchesTheOriginalWrites();
void NamcoSystem2BurningForceAndDragonSaberMatchTheOriginalWrites();
void NamcoSystem21SuzukaEffectsMatchTheOriginalWrites();
void NamcoSystem21SuzukaRaceMusicMatchesTheOriginalWrites();
