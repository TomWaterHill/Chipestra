// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// Plays every kind of Machine through the C ABI in the application's own call order. Declared here so
// native_lifecycle_tests.cpp can register it.

// One game per Machine variant, with the ROMs found under CHIPESTRA_ROM_ROOT: select a track, switch to
// another, select the same one again, stop and select, then reset the machine and select again. Audio must
// keep being submitted after every step (a Machine that registers its channels a second time into the sink
// the application keeps for the loaded game throws at every block, so nothing is submitted).
void EveryMachineKeepsPlayingThroughTheCAbiAfterSwitchesAndReset();

// Switches between two games ten times the way the application does (a new instance and a new endpoint stream per game,
// a track playing for a moment, then teardown). The endpoint queue must not overflow, and the thread count and the working
// set must not keep growing. Skipped without a render device or the ROMs.
void ManyGameSwitchesOverTheEndpointKeepTheOverflowAndTheResourcesFlat();

// Plays a song, pauses, selects another song and resumes, through the C ABI with a capturing output, for one game of several kinds of
// machine. The first 200 ms of the new song must be bit-identical to the same selection after a Stop and to a fresh start.
void SelectingATrackWhilePausedStartsTheNewSongFromAFreshPipeline();
