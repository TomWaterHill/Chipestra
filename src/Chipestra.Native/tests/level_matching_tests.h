// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

void LevelMatchingGainRaisesAndLowersTheMix();
void LevelMatchingLimiterKeepsTheMixBelowFullScale();
void LevelMatchingLimiterIsDeterministicAndLeavesQuietSignalsAlone();
void LevelMatchingRampSwitchesWithoutAStepAndEndsInBypass();
void LevelMatchingDoesNotChangeTheSongEndJudgement();
void LevelMatchingGameDefinitionAttributeAndAbiFunction();
void DcBlockRemovesAConstantOffsetOnlyWhenItIsOn();
void LeadTrimDropsOnlyTheSilenceBeforeTheFirstSound();
