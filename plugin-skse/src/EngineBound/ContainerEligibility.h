// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Virtual-inventory eligibility excludes merchant/prison chests, corpses
// and containers not owned by the player.

#pragma once

#include <cstdint>
#include <unordered_set>

namespace RE
{
	class TESObjectREFR;
}

namespace DwemerLogistics::EngineBound
{
	class ContainerEligibility
	{
	public:
		// Must be called once, after TESDataHandler has loaded forms (same
		// timing constraint as RecipeCatalog::Build - kDataLoaded).
		void Build();

		// false for merchant chests, prison-system
		// containers (confiscated items / jail inventory), corpses, and
		// containers owned by someone other than the player. True otherwise
		// (including unowned containers, which is the common case for
		// generic placed containers the player registers).
		bool IsEligibleForVirtualInventory(RE::TESObjectREFR* a_container) const;

	private:
		std::unordered_set<std::uint32_t> m_systemContainerFormIDs;
	};
}
