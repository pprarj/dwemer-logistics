// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Inject the three summon tomes into matching Conjuration leveled lists at runtime.
// Resolve known local FormIDs first, then EditorIDs; do not write plugin overrides.

#include "TomeDistribution.h"

#include "RE/T/TESDataHandler.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESLevItem.h"
#include "RE/T/TESObjectBOOK.h"

#include <array>
#include <utility>

namespace DwemerLogistics::EngineBound::TomeDistribution
{
	namespace
	{
		constexpr const char* kPluginFileName = "DwemerLogistics.esl";
		// Local FormIDs were checked against Skyrim.esm records.
		constexpr std::uint32_t kTomeLocalFormIDs[3] = { 0x802, 0x805, 0x808 };

		// Conjuration tome lists were checked directly in Skyrim.esm on 2026-10-18.
		// Resolve by local FormID first because EditorID tables may be absent at runtime.
		constexpr const char* kSkyrimFileName = "Skyrim.esm";

		struct TierLists
		{
			const char* tierExact;
			std::uint32_t tierExactFormID;
			const char* allVariant;
			std::uint32_t allVariantFormID;
		};

		// names the tier-exact list directly; the "All" sibling
		// is injected too for redundancy (- unconfirmed
		// which vendor chain(s), if any, feed from it instead of the
		// tier-exact list without an in-game test).
		constexpr TierLists kTargetLeveledLists[3] = {
			{ "LItemSpellTomes25Conjuration", 0x0A272B, "LItemSpellTomes25AllConjuration", 0x0A297E },  // Tier 1, Apprentice
			{ "LItemSpellTomes50Conjuration", 0x0A2730, "LItemSpellTomes50AllConjuration", 0x0A298D },  // Tier 2, Adept
			{ "LItemSpellTomes75Conjuration", 0x0A2736, "LItemSpellTomes75AllConjuration", 0x0A2983 },  // Tier 3, Expert
		};

		bool AppendEntry(RE::TESLevItem* a_list, RE::TESForm* a_tome)
		{
			if (!a_list || !a_tome) {
				return false;
			}

			const auto oldSize = a_list->entries.size();
			a_list->entries.resize(oldSize + 1);
			auto& entry = a_list->entries[oldSize];
			entry.form = a_tome;
			entry.count = 1;
			// Level 1 (not the tier's own level value, e.g. 50) matches how
			// the real entries already inside these lists are stored
			// (confirmed reading Skyrim.esm directly: every existing LVLO
			// entry in each list uses level=1) - the tier gating is the
			// CONTAINING list's own LVLD/LVLF/name, not a per-entry level
			// requirement.
			entry.level = 1;
			entry.pad0C = 0;
			entry.itemExtra = nullptr;

			// RE::TESLeveledList::numEntries mirrors entries.size (LLCT in
			// the on-disk format) - keep both in sync, same invariant the
			// real record already holds.
			a_list->numEntries = static_cast<std::uint8_t>(a_list->entries.size());
			return true;
		}
	}

	void InjectIntoVanillaLeveledLists()
	{
		auto* dataHandler = RE::TESDataHandler::GetSingleton();

		for (std::size_t i = 0; i < 3; ++i) {
			// Primary path: resolve by local form ID (-
			// does not depend on the game's EditorID lookup table at all),
			// EditorID kept as a fallback.
			RE::TESObjectBOOK* tome = dataHandler
				? dataHandler->LookupForm<RE::TESObjectBOOK>(kTomeLocalFormIDs[i], kPluginFileName)
				: nullptr;
			if (!tome) {
				tome = RE::TESForm::LookupByEditorID<RE::TESObjectBOOK>(kTomeEditorIDs[i]);
			}
			if (!tome) {
				spdlog::warn("TomeDistribution: spell tome '{}' not found - the automaton plugin was likely not "
							 "installed or failed to load. No leveled list injection performed for this tier "
							 ".",
					kTomeEditorIDs[i]);
				continue;
			}

			const std::pair<const char*, std::uint32_t> targets[] = {
				{ kTargetLeveledLists[i].tierExact, kTargetLeveledLists[i].tierExactFormID },
				{ kTargetLeveledLists[i].allVariant, kTargetLeveledLists[i].allVariantFormID },
			};
			for (const auto& [editorID, localFormID] : targets) {
				// FormID first, EditorID as the fallback (same order as the tomes).
				auto* list = dataHandler ? dataHandler->LookupForm<RE::TESLevItem>(localFormID, kSkyrimFileName) : nullptr;
				const char* via = "FormID";
				if (!list) {
					list = RE::TESForm::LookupByEditorID<RE::TESLevItem>(editorID);
					via = "EditorID";
				}
				if (!list) {
					spdlog::warn("TomeDistribution: leveled list '{}' ({:#010x}, {}) not found by FormID or "
								 "EditorID (CCOR or another overhaul may have renamed/removed it) - '{}' will not "
								 "be sold from that list.",
						editorID, localFormID, kSkyrimFileName, kTomeEditorIDs[i]);
					continue;
				}

				if (AppendEntry(list, tome)) {
					spdlog::info("TomeDistribution: injected '{}' ({:#010x}) into '{}' ({:#010x}, resolved by {}; "
								 "now {} entries) - runtime-only, no LVLI override written to the "
								 "plugin.",
						kTomeEditorIDs[i], tome->GetFormID(), editorID, list->GetFormID(), via, list->entries.size());
				}
			}
		}
	}
}
