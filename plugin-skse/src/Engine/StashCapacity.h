// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure Tier 1/2 compartment weight-limit calculation (500/1000 units).

#pragma once

#include <cstdint>

namespace DwemerLogistics::Engine
{
	// Largest N (<= a_requestedCount) such that a_currentWeight +
	// N * a_unitWeight does not exceed a_maxWeight. An item whose own
	// weight is <= 0 never fills the stash (same rule the game's own carry
	// weight already follows for weightless items) - such an item is
	// limited only by a_requestedCount, never by remaining capacity.
	std::uint32_t MaxUnitsThatFit(
		float a_currentWeight, float a_maxWeight, float a_unitWeight, std::uint32_t a_requestedCount);
}
