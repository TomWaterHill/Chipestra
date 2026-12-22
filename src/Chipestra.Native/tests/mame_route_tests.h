// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// The helper that derives a channel's RoutingGain and Pan from MAME route values (mame_route.h), and the Namco boards
// whose sound-generator gains come from it.

void MameRouteGivesEachSpeakerTheMameWeight();
void NamcoBoardGainsFollowTheMameRouteValues();
