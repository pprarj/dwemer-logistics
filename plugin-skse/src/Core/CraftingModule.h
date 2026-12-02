// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Crafting queue and recipe-catalog lifecycle wiring.

#pragma once

namespace DwemerLogistics::EngineBound
{
	class RecipeCatalog;
	class CraftExecutor;
	class CraftingStationKeywords;
}

namespace DwemerLogistics::Core::CraftingModule
{
	// Call once, from the kDataLoaded SKSE message handler.
	void OnDataLoaded();

	// Exposed so Core::UIModule can drive the crafting panel without
	// duplicating the singletons this module already owns.
	EngineBound::RecipeCatalog& GetRecipeCatalog();
	EngineBound::CraftExecutor& GetCraftExecutor();
	EngineBound::CraftingStationKeywords& GetStationKeywords();
}
