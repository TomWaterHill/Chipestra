// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Exceptions thrown while the playback thread renders: the pump's own record, and the same record through the C ABI.
// Declared here so native_lifecycle_tests.cpp can register them.

// PlaybackPump alone: three exceptions in a row stop the rendering, a success in between resets the count, and
// the log gets the first exception and the fault only.
void PlaybackPumpStopsRenderingAfterThreeExceptionsInARow();

// Through the C ABI with a Machine that starts throwing: chipestra_get_playback_fault reports the fault, no more
// audio is submitted, the log file has the lines, and stopping clears the record so playback can start again.
void PlaybackFaultIsReportedThroughTheCAbi();

// PlaybackPump alone: with a lead the first blocks are rendered at once and the pump stays ahead of real time; without
// one it renders in step with real time. Blocks it had to give up are counted.
void PlaybackPumpWithALeadRendersAheadOfRealTime();

// PlaybackPump::Pause waits for a block that is being rendered, so that when it returns the pump is idle.
void PlaybackPumpPauseWaitsForTheBlockInProgress();
