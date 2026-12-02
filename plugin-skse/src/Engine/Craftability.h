// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure per-ingredient craftable-count calculation from the virtual inventory.

#pragma once

#include "Recipe.h"
#include "VirtualInventory.h"

#include <cstdint>

namespace DwemerLogistics::Engine
{
	// Largest N such that every ingredient of a_recipe has at least
	// N * ingredient.count available in a_inventory (summed across every
	// source - player and containers alike; PlanConsumption is what
	// decides which source each unit actually draws from). 0 if any
	// ingredient is missing entirely, or if the recipe has no ingredients
	// at all (never true for a real COBJ, but treated as 0 rather than
	// "infinite" defensively).
	std::uint32_t MaxCraftable(const Recipe& a_recipe, const VirtualInventory& a_inventory);
}
