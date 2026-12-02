// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Detect Complete Crafting Overhaul Remastered and log compatibility diagnostics.
// Recipe conditions are evaluated through the engine; overhaul menu filters are separate.

#pragma once

namespace DwemerLogistics::EngineBound::CCORCompat
{
	// Confirmed real plugin filename, taken directly from CCOR's own
	// published compatibility guide (nexusmods.com/skyrimspecialedition/
	// articles/1467, - not guessed): "Load Complete
	// Crafting Overhaul_Remastered.esp, along with the mod you wish to
	// patch, into SSEEdit." Checked via
	// RE::TESDataHandler::LookupLoadedModByName (confirmed real in
	// TESDataHandler.h) - true only if CCOR is an ACTIVE plugin in this
	// load order, not merely present on disk.
	bool IsLoaded();

	// Logs a dedicated info block - call once, from
	// kDataLoaded, after EngineBound::RecipeCatalog::Build so the log
	// makes it clear RecipesForBench already evaluates any CCOR-injected
	// conditions the same way it evaluates every other COBJ condition
	//. See for the full reasoning behind
	// what this block says.
	void LogCompatibilityInfo();
}
