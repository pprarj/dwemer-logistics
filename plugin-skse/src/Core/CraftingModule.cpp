// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Crafting queue and recipe-catalog lifecycle wiring.

#include "CraftingModule.h"

#include "AppConfig.h"
#include "EngineBound/CCORCompat.h"
#include "EngineBound/CraftExecutor.h"
#include "EngineBound/CraftingStationKeywords.h"
#include "EngineBound/RecipeCatalog.h"
#include "EngineBound/SkillMapping.h"

namespace DwemerLogistics::Core::CraftingModule
{
	namespace
	{
		EngineBound::SkillMapping g_skillMapping;
		EngineBound::RecipeCatalog g_recipeCatalog;
		EngineBound::CraftExecutor g_craftExecutor;
		EngineBound::CraftingStationKeywords g_stationKeywords;
	}

	void OnDataLoaded()
	{
		g_skillMapping.Initialize();
		g_stationKeywords.Initialize();
		g_recipeCatalog.Build();
		g_craftExecutor.Initialize(&g_skillMapping, AppConfig::Get().craftingQueue.secondsPerUnit);
		// dedicated log block after the recipe
		// catalog is built, so it is clear whether RecipesForBench already
		// includes CCOR-conditioned recipes in this load order.
		EngineBound::CCORCompat::LogCompatibilityInfo();

		spdlog::info("CraftingModule: Module A EngineBound ready ({} recipe(s) cataloged, "
					 "{:.2f}s per produced unit from config).",
			g_recipeCatalog.Count(), AppConfig::Get().craftingQueue.secondsPerUnit);
	}

	EngineBound::RecipeCatalog& GetRecipeCatalog() { return g_recipeCatalog; }
	EngineBound::CraftExecutor& GetCraftExecutor() { return g_craftExecutor; }
	EngineBound::CraftingStationKeywords& GetStationKeywords() { return g_stationKeywords; }
}
