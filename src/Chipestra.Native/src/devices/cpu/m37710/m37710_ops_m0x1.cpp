// license:BSD-3-Clause
// copyright-holders:R. Belmont, Karl Stenerud
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/cpu/m37710/{m37710.cpp,m37710.h,m37710cm.h,m37710il.h,m37710op.h,m37710o0.cpp..m37710o3.cpp}
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#include "mame_derived_m37702_adapter.h"

#include "m37710_cm.h"
#include "m37710_il.h"
#define EXECUTION_MODE EXECUTION_MODE_M0X1
#include "m37710_op.h"
