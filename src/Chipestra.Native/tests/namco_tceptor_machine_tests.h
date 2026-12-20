// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Namco Thunder Ceptor sound hardware: the machine is registered, every listed track sounds, a request after another request
// gives the same output as a fresh machine, and the writes to the YM2151 and to the first audio CPU's shared RAM match a
// recording of the original. The real-ROM checks skip when CHIPESTRA_ROM_ROOT is not set.

void NamcoTceptorMachineIsRegistered();
void NamcoTceptorRealRomEveryListedTrackSounds();
void NamcoTceptorRealRomSwitchingSongsMatchesAFreshMachine();
void NamcoTceptorMatchesTheOriginalWrites();
void NamcoTceptorSecondPortMatchesTheOriginalDacWrites();
void NamcoTceptorDacIsIdleWhileASongPlays();
void NamcoTceptorNameEntrySongKeepsRunning();
