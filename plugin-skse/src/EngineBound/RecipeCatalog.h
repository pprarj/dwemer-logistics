// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Catalog constructible-object recipes and evaluate live conditions for the current station.

#pragma once

#include "Engine/Recipe.h"

#include <vector>

namespace RE
{
	class BGSConstructibleObject;
	class BGSKeyword;
}

namespace DwemerLogistics::EngineBound
{
	class RecipeCatalog
	{
	public:
		// Enumerates every BGSConstructibleObject currently loaded. Must be
		// called at or after SKSE's kDataLoaded message - TESDataHandler has
		// nothing to enumerate before that.
		void Build();

		std::size_t Count() const { return m_entries.size(); }

		// Recipes whose benchKeyword matches a_benchKeyword, with
		// conditionsPassed freshly evaluated against the player's CURRENT
		// state (perks/globals/quest stage can change between calls, so this
		// is never cached - only the ingredient/result/keyword data is cached
		// by Build).
		std::vector<Engine::Recipe> RecipesForBench(RE::BGSKeyword* a_benchKeyword) const;

		// Diagnostic (regression report: a recipe with plenty of material in
		// range still does not appear at a station, or only appears once the
		// player personally carries at least one unit of some item): dumps,
		// at spdlog::debug, the raw CTDA condition chain of every recipe
		// matching a_benchKeyword whose conditions currently evaluate FALSE
		// (conditionsPassed would be false) - so a condition unrelated to the
		// virtual inventory (e.g. a GetItemCount check against the PLAYER's
		// own inventory specifically, added by a smithing overhaul mod) is
		// visible instead of only ever showing up as "recipe not listed" with
		// no reason. No-op if a_benchKeyword is null.
		void LogConditionDetail(RE::BGSKeyword* a_benchKeyword) const;

	private:
		struct CatalogEntry
		{
			Engine::Recipe cachedRecipe;                    // conditionsPassed left false here
			RE::BGSKeyword* benchKeyword = nullptr;
			RE::BGSConstructibleObject* source = nullptr;   // for fresh condition evaluation
		};

		std::vector<CatalogEntry> m_entries;
	};
}
