// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// The Model 3 sound board (68000 + two SCSPs, with or without a digital sound board): the registration of the machine and its variants.
void Model3MachineIsRegisteredAndBuildsTheMessageOfATrack();
void Model3MpegChannelsKeepTheirSides();

// With CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR (model3/<game>/real_game/midi_raw.txt and scsp_writes.txt): the register writes of
// the sound 68000 to the first SCSP, in the first seconds, are the original's.
void Model3ViaDefinitionXmlRealRomMatchesTheOriginal();
void Model3DigitalSoundBoardsStartTheirMusicSoonAfterTheRequest();
