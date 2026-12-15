// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Namco Galaga-family boards (Dig Dug, Xevious): the machine is registered, the driver description is checked, a request sounds
// within 0.1 s, switching requests gives the same output as a fresh machine, and the sound CPU's writes match a recording
// of the original game. The real-ROM checks skip when CHIPESTRA_ROM_ROOT is not set (the recording check also needs
// CHIPESTRA_REFERENCE_DIR).

void NamcoGalagaMachineIsRegistered();
void NamcoGalagaDriverConfigIsChecked();
void NamcoGalagaRealRomRequestsSoundAtOnce();
void NamcoGalagaRealRomSwitchingRequestsMatchesAFreshMachine();
void NamcoGalagaDigDugMatchesTheOriginalWrites();
void NamcoGalagaXeviousMatchesTheOriginalWrites();
void NamcoGalagaXeviousRepeatedTuneMatchesTheOriginalWrites();
void NamcoGalagaDigDugWalkingTuneAndHurryUpMatchTheOriginalSoundTest();
void NamcoGalagaBosconianMatchesTheOriginalWrites();
void NamcoGalagaBosconianMatchesTheOriginalLevels();
void NamcoGalagaXeviousNoiseMatchesTheOriginalLevels();
