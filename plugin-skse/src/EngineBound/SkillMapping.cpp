// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Map supported bench keywords to the crafting skill used for XP.

#include "SkillMapping.h"

#include "RE/B/BGSKeyword.h"
#include "RE/T/TESForm.h"

namespace DwemerLogistics::EngineBound
{
	void SkillMapping::Initialize()
	{
		m_forge = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("CraftingSmithingForge");
		// Checked against actual workbench keyword records: CraftingSmelter is correct;
		// CraftingSmithingSmelter is not the vanilla smelter keyword.
		m_smelter = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("CraftingSmelter");

		if (!m_forge) {
			spdlog::warn("SkillMapping: keyword 'CraftingSmithingForge' not found - "
						 "check the load order (unresolved EditorID).");
		}
		if (!m_smelter) {
			spdlog::warn("SkillMapping: keyword 'CraftingSmelter' not found.");
		}
	}

	std::optional<RE::ActorValue> SkillMapping::SkillForBenchKeyword(RE::BGSKeyword* a_benchKeyword) const
	{
		if (!a_benchKeyword) {
			return std::nullopt;
		}

		if (a_benchKeyword == m_forge || a_benchKeyword == m_smelter) {
			return RE::ActorValue::kSmithing;
		}

		// Cooking pot, tanning rack, or an unrecognized (e.g. CCOR-added)
		// keyword: no vanilla skill maps to it. Returning nullopt here means
		// CraftExecutor grants no XP rather than guessing.
		return std::nullopt;
	}
}
