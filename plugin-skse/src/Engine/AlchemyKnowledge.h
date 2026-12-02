// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure ingredient grouping by shared known effects, with availability filters.

#pragma once

#include "ItemRef.h"
#include "VirtualInventory.h"

#include <cstdint>
#include <vector>

namespace DwemerLogistics::Engine
{
	// One ingredient's known effect(s). effectFormIDs come from the real
	// record (RE::IngredientItem::effects[].baseEffect->GetFormID), not
	// guessed - EngineBound is responsible for populating this from a real
	// form before calling GroupIngredientsByEffect. An ingredient with no
	// known effects (empty vector) simply never joins any group.
	struct AlchemyIngredientKnowledge
	{
		ItemRef item;
		std::vector<std::uint32_t> effectFormIDs;
	};

	struct AlchemyEffectGroup
	{
		std::uint32_t effectFormID = 0;
		std::vector<ItemRef> ingredients;  // sorted by formID for determinism
	};

	// Only considers ingredients with Available(item) >= 1 in a_inventory
	// (matches the free-selection tab, which also only ever lists items the
	// virtual inventory actually backs -) and only
	// returns effects shared by 2+ of them. Groups are sorted by
	// effectFormID for determinism; display name resolution (looking up the
	// RE::EffectSetting's GetName) is EngineBound/UI's job, since this
	// layer has no RE:: access at all.
	std::vector<AlchemyEffectGroup> GroupIngredientsByEffect(
		const std::vector<AlchemyIngredientKnowledge>& a_ingredients, const VirtualInventory& a_inventory);
}
