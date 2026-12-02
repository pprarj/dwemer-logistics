// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure per-ingredient craftable-count calculation from the virtual inventory.

#include "Craftability.h"

#include <algorithm>
#include <limits>

namespace DwemerLogistics::Engine
{
	std::uint32_t MaxCraftable(const Recipe& a_recipe, const VirtualInventory& a_inventory)
	{
		if (a_recipe.ingredients.empty()) {
			return 0;
		}

		std::uint32_t maxCount = std::numeric_limits<std::uint32_t>::max();
		for (const auto& ingredient : a_recipe.ingredients) {
			if (ingredient.count == 0) {
				continue;  // malformed COBJ entry - never divide by zero
			}
			const auto available = a_inventory.Available(ingredient.item);
			maxCount = std::min(maxCount, available / ingredient.count);
		}

		return maxCount == std::numeric_limits<std::uint32_t>::max() ? 0 : maxCount;
	}
}
