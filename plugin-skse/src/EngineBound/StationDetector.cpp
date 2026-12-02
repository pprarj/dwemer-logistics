// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Read occupied furniture rather than treating nearby stations as occupied.
// Alchemy uses its own keyword because it has no constructible-object recipe catalog.

#include "StationDetector.h"

#include "CraftingStationKeywords.h"
#include "RecipeCatalog.h"

#include "RE/B/BGSKeyword.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESFurniture.h"
#include "RE/T/TESObjectREFR.h"

#include <format>

namespace DwemerLogistics::EngineBound::StationDetector
{
	namespace
	{
		//.get on the ObjectRefHandle - confirmed pattern from the
		// pre- version of this file, which compiled clean against the
		// real CommonLibSSE-NG before being (incorrectly) replaced by
		// proximity search.
		RE::TESFurniture* OccupiedFurniture()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return nullptr;
			}
			auto furnitureRef = player->GetOccupiedFurniture().get();
			if (!furnitureRef) {
				return nullptr;
			}
			auto* baseObject = furnitureRef->GetBaseObject();
			return baseObject ? baseObject->As<RE::TESFurniture>() : nullptr;
		}
	}

	RE::BGSKeyword* CurrentBenchKeyword(const RecipeCatalog& a_catalog, const CraftingStationKeywords& a_knownStations)
	{
		auto* furniture = OccupiedFurniture();
		if (!furniture) {
			return nullptr;
		}

		RE::BGSKeyword* matchedKeyword = nullptr;
		furniture->ForEachKeyword([&](RE::BGSKeyword* a_keyword) {
			if (a_keyword && a_knownStations.IsKnownStation(a_keyword) &&
				!a_catalog.RecipesForBench(a_keyword).empty()) {
				matchedKeyword = a_keyword;
				return RE::BSContainer::ForEachResult::kStop;
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});

		return matchedKeyword;
	}

	bool IsAtAlchemyLab(RE::BGSKeyword* a_alchemyKeyword)
	{
		if (!a_alchemyKeyword) {
			return false;
		}
		auto* furniture = OccupiedFurniture();
		if (!furniture) {
			return false;
		}

		bool matched = false;
		furniture->ForEachKeyword([&](RE::BGSKeyword* a_keyword) {
			if (a_keyword == a_alchemyKeyword) {
				matched = true;
				return RE::BSContainer::ForEachResult::kStop;
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return matched;
	}

	std::string DescribeOccupiedFurniture()
	{
		auto* furniture = OccupiedFurniture();
		if (!furniture) {
			return "not occupying any furniture (GetOccupiedFurniture() returned null)";
		}

		std::string keywords;
		furniture->ForEachKeyword([&](RE::BGSKeyword* a_keyword) {
			if (a_keyword) {
				if (!keywords.empty()) {
					keywords += ", ";
				}
				keywords += a_keyword->GetFormEditorID();
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		if (keywords.empty()) {
			keywords = "(no keywords)";
		}

		const char* name = furniture->GetName();
		return std::format("occupying '{}' (formID {:#010x}), keywords: [{}]", name && name[0] != '\0' ? name : "?",
			furniture->GetFormID(), keywords);
	}
}
