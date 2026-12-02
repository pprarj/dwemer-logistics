// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Read occupied furniture rather than treating nearby stations as occupied.
// Alchemy uses its own keyword because it has no constructible-object recipe catalog.

#pragma once

#include <string>

namespace RE
{
	class BGSKeyword;
}

namespace DwemerLogistics::EngineBound
{
	class RecipeCatalog;
	class CraftingStationKeywords;

	namespace StationDetector
	{
		// Returns the benchKeyword of the furniture the player is
		// currently OCCUPYING (Actor::GetOccupiedFurniture - requires
		// real activation, not just proximity), if that keyword is BOTH a
		// known vanilla station keyword (a_knownStations,
		// - without this, ANY keyword shared with ANY cataloged COBJ
		// recipe would match, which let an unrelated decorative furniture
		// piece get detected as a station in a heavily modded load order)
		// AND has at least one recipe in a_catalog. nullptr if the player
		// is not occupying any matching furniture.
		RE::BGSKeyword* CurrentBenchKeyword(
			const RecipeCatalog& a_catalog, const CraftingStationKeywords& a_knownStations);

		// True if the player is currently occupying furniture carrying
		// a_alchemyKeyword (the vanilla Alchemy Lab keyword -
		//). Alchemy has no COBJ/benchKeyword system, so
		// this is a separate check from CurrentBenchKeyword rather than an
		// extra case inside it - added for (author
		// feedback: the panel should show only the tab matching the
		// station the player is actually occupying).
		bool IsAtAlchemyLab(RE::BGSKeyword* a_alchemyKeyword);

		// Diagnostic only (investigation) - never used
		// for any detection decision. Describes whatever furniture
		// Actor::GetOccupiedFurniture currently returns (name, formID,
		// every keyword it carries), or explicitly says there is none, so
		// an in-game test can be correlated against a real log line instead
		// of guessing why a station wasn't recognized.
		std::string DescribeOccupiedFurniture();
	}
}
