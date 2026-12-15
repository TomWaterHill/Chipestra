// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Namco CUS60 boards (Pac-Land, Sky Kid hardware, Baraduke hardware): the machines are registered, a song sounds
// almost at once, switching songs gives the same output as a fresh machine, and only the left volume register of
// a voice is heard (the chip is used in its mono mode). The real-ROM checks skip when CHIPESTRA_ROM_ROOT is not set.

void NamcoCus60MachinesAreRegistered();
void NamcoCus60RealRomSongsSoundAtOnce();
void NamcoCus60RealRomSwitchingSongsMatchesAFreshMachine();
void NamcoCus60RealRomChannelsFollowTheLeftVolumeOnly();
void NamcoCus60RealRomRepeatedRequestKeepsTheSongLooping();
void NamcoCus60PacLandMatchesTheOriginalWrites();
