// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Map supported bench keywords to the crafting skill used for XP.

#pragma once

#include "RE/A/ActorValues.h"

#include <optional>

namespace RE
{
	class BGSKeyword;
}

namespace DwemerLogistics::EngineBound
{
	class SkillMapping
	{
	public:
		// Resolves the known vanilla bench keywords by EditorID. Must be
		// called after forms are loaded (SKSE kDataLoaded message or later) -
		// calling earlier means TESDataHandler has nothing to look up yet.
		void Initialize();

		// Returns the skill to grant XP for when crafting at a station with
		// this benchKeyword, or std::nullopt if the keyword is not recognized
		// (unrecognized station -> no XP granted, logged, never guessed).
		std::optional<RE::ActorValue> SkillForBenchKeyword(RE::BGSKeyword* a_benchKeyword) const;

	private:
		RE::BGSKeyword* m_forge = nullptr;
		RE::BGSKeyword* m_smelter = nullptr;
	};
}
