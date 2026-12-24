// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// The Model 2 sound board (68000 + SCSP): the registration of the machine and its variant.
void Model2ScspMachineIsRegisteredAndPlaysFromRealRoms();
void Model2ScspMachineBuildsTheMessageOfATrackAndItsSet();

// The SCSP ignores writes to 0x7C0-0x7FF: the delay address table ends at 0x7BF.
void ScspWritesAfterTheDelayAddressTableAreIgnored();

// A DSP step that writes MEMS (IWT) and reads the same word reads the value from before the write.
void ScspDspDoesNotPassTheWrittenMemsWordOnInTheSameStep();

// With CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR (model2/<game>/real_game/midi.txt and scsp_writes.txt): the register writes of
// the sound 68000 to the SCSP, in the first seconds, are the original's.
void Model2ScspViaDefinitionXmlRealRomMatchesTheOriginal();
