// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "audio_output.h"
#include "chipestra_abi.h"

#include <memory>

// Internal seam for the native tests (C++ linkage, not part of the C ABI): gives an instance whose machine is loaded
// and that has no output yet the output `output`, so a test can capture the audio the playback pump renders.
ChipestraResult ChipestraTestSelectOutput(ChipestraHandle handle, std::unique_ptr<IAudioOutput> output);
