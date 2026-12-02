// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Resolve supported creation stations: forge, smelter, tanning rack and cooking pot.
// Grindstone and armor workbench temper existing items and must not list creation recipes.

#include "CraftingStationKeywords.h"

#include "RE/B/BGSKeyword.h"
#include "RE/T/TESForm.h"

namespace DwemerLogistics::EngineBound
{
	void CraftingStationKeywords::Initialize()
	{
		m_forge = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("CraftingSmithingForge");
		// Checked against actual workbench keyword records: CraftingSmelter is correct;
		// CraftingSmithingSmelter is not the vanilla smelter keyword.
		m_smelter = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("CraftingSmelter");
		m_cookpot = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("CraftingCookpot");
		m_tanningRack = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("CraftingTanningRack");

		if (!m_forge) {
			spdlog::warn("CraftingStationKeywords: keyword 'CraftingSmithingForge' not found.");
		}
		if (!m_smelter) {
			spdlog::warn("CraftingStationKeywords: keyword 'CraftingSmelter' not found.");
		}
		if (!m_cookpot) {
			spdlog::warn("CraftingStationKeywords: keyword 'CraftingCookpot' not found.");
		}
		if (!m_tanningRack) {
			spdlog::warn("CraftingStationKeywords: keyword 'CraftingTanningRack' not found.");
		}
	}

	bool CraftingStationKeywords::IsKnownStation(RE::BGSKeyword* a_keyword) const
	{
		if (!a_keyword) {
			return false;
		}
		// CraftingSmithingSharpeningWheel/
		// CraftingSmithingArmorTable deliberately excluded - see this file's
		// header comment.
		return a_keyword == m_forge || a_keyword == m_smelter || a_keyword == m_cookpot ||
			   a_keyword == m_tanningRack;
	}
}
