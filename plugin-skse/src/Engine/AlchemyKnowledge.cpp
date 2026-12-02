// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure ingredient grouping by shared known effects, with availability filters.

#include "AlchemyKnowledge.h"

#include <algorithm>
#include <unordered_map>

namespace DwemerLogistics::Engine
{
	std::vector<AlchemyEffectGroup> GroupIngredientsByEffect(
		const std::vector<AlchemyIngredientKnowledge>& a_ingredients, const VirtualInventory& a_inventory)
	{
		std::unordered_map<std::uint32_t, std::vector<ItemRef>> buckets;

		for (const auto& ingredient : a_ingredients) {
			if (a_inventory.Available(ingredient.item) < 1) {
				continue;
			}
			for (const auto effectFormID : ingredient.effectFormIDs) {
				buckets[effectFormID].push_back(ingredient.item);
			}
		}

		std::vector<AlchemyEffectGroup> groups;
		for (auto& [effectFormID, ingredients] : buckets) {
			if (ingredients.size() < 2) {
				continue;  // no possible recipe with only 1 ingredient carrying this effect
			}
			std::sort(ingredients.begin(), ingredients.end(),
				[](const ItemRef& a, const ItemRef& b) { return a.formID < b.formID; });
			groups.push_back(AlchemyEffectGroup{ effectFormID, std::move(ingredients) });
		}

		std::sort(groups.begin(), groups.end(),
			[](const AlchemyEffectGroup& a, const AlchemyEffectGroup& b) { return a.effectFormID < b.effectFormID; });

		return groups;
	}
}
