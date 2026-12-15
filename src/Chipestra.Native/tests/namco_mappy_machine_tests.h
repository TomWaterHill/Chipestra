// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Namco Mappy-family boards (Super Pac-Man hardware, Mappy hardware): the machines are registered, a request sounds
// within 0.1 s, and switching requests gives the same output as a fresh machine. The real-ROM checks skip when
// CHIPESTRA_ROM_ROOT is not set.

void NamcoMappyMachinesAreRegistered();
void NamcoMappyRealRomRequestsSoundAtOnce();
void NamcoMappyRealRomSwitchingRequestsMatchesAFreshMachine();
void NamcoMappyToypopMatchesTheOriginalSoundTest();
void NamcoMappyLibbleRabbleMatchesTheOriginalSoundTest();
void NamcoMappyMappyMatchesTheOriginalSoundTest();
void NamcoMappyTowerOfDruagaMatchesTheOriginalSoundTest();
void NamcoMappyGrobdaMatchesTheOriginalSoundTest();
void NamcoMappyGaplusMatchesTheOriginalSoundTest();
void NamcoMusicStopSilencesTheBoardAndTheNextTunePlays();
void NamcoRequestHoldEndsARepeatingTune();
