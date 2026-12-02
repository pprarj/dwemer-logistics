// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Build pure ingredient/effect snapshots from live game records.

#pragma once

#include "Engine/AlchemyKnowledge.h"

#include <vector>

namespace DwemerLogistics::Engine
{
	class VirtualInventory;
}

namespace DwemerLogistics::EngineBound
{
	// One entry per RE::IngredientItem the virtual inventory knows about
	// (Engine::VirtualInventory::KnownItems, filtered to ingredients),
	// regardless of current stock - Engine::GroupIngredientsByEffect is the
	// one that filters by Available >= 1, so this stays a pure "what do we
	// know" listing.
	std::vector<Engine::AlchemyIngredientKnowledge> BuildAlchemyIngredientKnowledge(
		const Engine::VirtualInventory& a_virtualInventory);
}
