// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure snapshot of a constructible recipe, ingredients and evaluated conditions.

#pragma once

#include "ItemRef.h"

#include <cstdint>
#include <string>
#include <vector>

namespace DwemerLogistics::Engine
{
	struct RecipeIngredient
	{
		ItemRef item;
		std::uint32_t count = 1;
	};

	struct Recipe
	{
		// Source COBJ formID, kept only for logging/identification - never used
		// as a persistence key (see ItemRef identity rule).
		std::uint32_t sourceFormID = 0;

		ItemRef resultItem;
		std::uint32_t resultCount = 1;
		std::vector<RecipeIngredient> ingredients;

		// Filename of the plugin that LAST overrode this COBJ record (its
		// winning override in load order, not necessarily the plugin that
		// first created it) - same "which mod is actually responsible for
		// what I'm seeing" need ItemRef::pluginName already serves for
		// containers/items, just for the recipe's own source record.
		// Diagnostic-only for now (regression report: a recipe visible at a
		// station the vanilla game would never offer a creation menu at,
		// e.g. a Grindstone/tempering station showing Skyforge-exclusive
		// weapons - the winning plugin identifies which mod's COBJ override
		// is responsible, without guessing).
		std::string sourcePluginName;

		// benchKeyword identifies which furniture/station exposes this recipe
		// (forge, grindstone, armor workbench, smelter, tanning rack, cooking
		// pot -). Alchemy has no COBJ and never populates
		// this struct (see Module C instead).
		std::string benchKeyword;

		// Filled by the EngineBound layer after evaluating the COBJ's CTDA
		// block against the player actor.
		// A Recipe with conditionsPassed == false must never be offered to the
		// player or produced by the queue.
		bool conditionsPassed = false;
	};
}
