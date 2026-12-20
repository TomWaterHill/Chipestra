// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Namco Pac-Man-family boards (Pac-Man, Rally-X): the machines are registered, a request sounds
// within 0.1 s, and switching requests gives the same output as a fresh machine. The real-ROM checks skip when
// CHIPESTRA_ROM_ROOT is not set.

void NamcoPacmanMachinesAreRegistered();
void NamcoPacmanRealRomRequestsSoundAtOnce();
void NamcoPacmanRealRomSwitchingRequestsMatchesAFreshMachine();
void NamcoPacmanTunesMatchTheOriginalGame();
void NewRallyXTune3DoesNotDependOnWhatSoundedBefore();
