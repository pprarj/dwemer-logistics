// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Resolve supported creation stations: forge, smelter, tanning rack and cooking pot.
// Grindstone and armor workbench temper existing items and must not list creation recipes.

#pragma once

namespace RE
{
	class BGSKeyword;
}

namespace DwemerLogistics::EngineBound
{
	class CraftingStationKeywords
	{
	public:
		// Resolves every keyword by EditorID. Call once,
		// after forms are loaded (kDataLoaded or later). A keyword that
		// fails to resolve is simply excluded from IsKnownStation - see
		// for which EditorIDs are unconfirmed against a real
		// record.
		void Initialize();

		bool IsKnownStation(RE::BGSKeyword* a_keyword) const;

	private:
		RE::BGSKeyword* m_forge = nullptr;
		RE::BGSKeyword* m_smelter = nullptr;
		RE::BGSKeyword* m_cookpot = nullptr;
		RE::BGSKeyword* m_tanningRack = nullptr;
	};
}
