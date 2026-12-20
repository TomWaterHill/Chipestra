// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Namco System 86 sound hardware (Genpei Toma Den, Rolling Thunder): the machines are registered, every listed track
// sounds, a request after another request gives the same output as a fresh machine, and the MCU's writes to the
// YM2151 and the CUS30 match a recording of the original. The real-ROM checks skip when CHIPESTRA_ROM_ROOT is not set.

void NamcoSystem86MachinesAreRegistered();
void NamcoSystem86RealRomEveryListedTrackSounds();
void NamcoSystem86RealRomSwitchingSongsMatchesAFreshMachine();
void NamcoSystem86MatchesTheOriginalWrites();
