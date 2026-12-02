// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Detect Complete Crafting Overhaul Remastered and log compatibility diagnostics.
// Recipe conditions are evaluated through the engine; overhaul menu filters are separate.

#include "CCORCompat.h"

#include "RE/T/TESDataHandler.h"

#include <string_view>

namespace DwemerLogistics::EngineBound::CCORCompat
{
	namespace
	{
		// See CCORCompat.h - confirmed real filename, not guessed.
		constexpr std::string_view kPluginFileName = "Complete Crafting Overhaul_Remastered.esp";
	}

	bool IsLoaded()
	{
		auto* dataHandler = RE::TESDataHandler::GetSingleton();
		return dataHandler && dataHandler->LookupLoadedModByName(kPluginFileName) != nullptr;
	}

	void LogCompatibilityInfo()
	{
		if (!IsLoaded()) {
			spdlog::info("CCORCompat: Complete Crafting Overhaul Remastered not detected in this load order.");
			return;
		}

		// CCOR gates recipes with CTDA checks on station-specific CCO_ globals.
		// RecipeCatalog evaluates the full condition block through the engine.
		// This honors active globals; it does not emulate the overhaul menu filters.
		spdlog::info(
			"CCORCompat: Complete Crafting Overhaul Remastered (CCOR) detected in this load order. "
			"Recipe conditions (including CCOR's own CCO_-global category conditions) are evaluated "
			"exactly like the vanilla crafting menu (EngineBound::RecipeCatalog) - no "
			"special-casing needed. Check recipe conditions if a CCOR recipe with all required "
			"materials present never appears in this panel's list.");
	}
}
