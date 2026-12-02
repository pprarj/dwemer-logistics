// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Read engine menu/input state and combine it with the last render snapshot.

#pragma once

#include "Engine/HotkeyContext.h"

namespace DwemerLogistics::EngineBound
{
	// Adds only engine state; the caller supplies its render-thread SMF snapshot.
	void ReadHotkeyContext(Engine::HotkeyContext& a_context);
}
