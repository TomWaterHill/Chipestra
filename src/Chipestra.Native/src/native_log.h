// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include <string>

// Appends one line (with a local time stamp) to %LOCALAPPDATA%\Chipestra\logs\native.log. Best effort: a
// failure to write is ignored, and nothing is written once the file is larger than 1 MiB. Safe to call from any thread.
void AppendNativeLog(const std::string& line);
