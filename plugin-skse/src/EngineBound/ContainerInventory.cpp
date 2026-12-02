// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Live inventory counts and transfer eligibility. Protect quest items, equipped
// items, favorites and hotkey-assigned items; handle ExtraContainerChanges-only entries.

#include "ContainerInventory.h"

#include "RE/E/ExtraCount.h"
#include "RE/E/ExtraDataList.h"
#include "RE/E/ExtraHotkey.h"
#include "RE/E/ExtraWorn.h"
#include "RE/E/ExtraWornLeft.h"
#include "RE/I/InventoryChanges.h"
#include "RE/I/InventoryEntryData.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESObjectREFR.h"

#include <algorithm>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace DwemerLogistics::EngineBound
{
	namespace
	{
		bool AcceptAny(const RE::InventoryEntryData*) { return true; }
		bool RejectQuestObjects(const RE::InventoryEntryData* a_entry) { return !a_entry->IsQuestObject(); }

		// How many units a single RE::ExtraDataList represents - an explicit
		// RE::ExtraCount if present, otherwise 1 (a single tagged instance,
		// e.g. one specific worn/enchanted/quest-flagged copy).
		std::int64_t UnitsInExtraList(const RE::ExtraDataList* a_xList)
		{
			const auto* extraCount = a_xList->GetByType<RE::ExtraCount>();
			return extraCount ? extraCount->count : 1;
		}

		template <class Predicate>
		std::uint32_t CountOf(RE::InventoryChanges* a_invChanges, RE::TESBoundObject* a_object, Predicate a_predicate)
		{
			if (!a_invChanges || !a_object) {
				return 0;
			}

			// Regression report (container-side reads returning 0/undercounting
			// for an item the container visibly holds): NOT
			// a_invChanges->GetCount(a_object, a_predicate) - confirmed by
			// reading InventoryChanges.h that GetCount's entryList scan
			// BREAKS ON THE FIRST node whose object matches a_object, so a
			// second InventoryEntryData node for the same object (created
			// e.g. by a later RemoveItem/give-to-container call producing a
			// distinct extra-data state instead of merging into the existing
			// stack) is silently ignored - same class of bug
			// already found and fixed for the player-inventory side
			// (EnumerateDepositEligibleContents manually sums every matching
			// node instead of calling GetCount). This mirrors that fix for
			// the container-side callers (QueryContainerCount/
			// QueryNonQuestItemCount/EnumerateImpl) that still went through
			// GetCount. Base container template count (GetCount's own
			// baseline before adding the delta) is preserved so a never-
			// touched template item still counts.
			std::int64_t total = 0;
			if (auto* owner = a_invChanges->owner) {
				if (auto* baseContainer = owner->GetContainer()) {
					total += std::abs(baseContainer->GetObjectCount(a_object));
				}
			}
			if (a_invChanges->entryList) {
				for (auto* entry : *a_invChanges->entryList) {
					if (entry && entry->object == a_object && a_predicate(entry)) {
						total += entry->countDelta;
					}
				}
			}
			return total > 0 ? static_cast<std::uint32_t>(total) : 0;
		}

		// Shared by EnumerateContainerContents/EnumerateNonQuestContainerContents -
		// a_predicate decides which stacks count toward a_callback's reported
		// total (see RejectQuestObjects above).
		template <class Predicate>
		void EnumerateImpl(RE::TESObjectREFR* a_container,
			const std::function<void(RE::TESBoundObject*, std::uint32_t)>& a_callback, Predicate a_predicate)
		{
			if (!a_container) {
				return;
			}

			auto* invChanges = a_container->GetInventoryChanges();
			std::vector<RE::TESBoundObject*> seen;

			// Objects with a runtime delta (anything the container's contents
			// have changed away from the record's static template). Reads the
			// public `object` member directly rather than calling GetObject -
			// GetObject is a GDI macro on Windows (wingdi.h) that would otherwise
			// silently rewrite the call to GetObjectA/GetObjectW depending on
			// include order.
			if (invChanges && invChanges->entryList) {
				for (auto* entry : *invChanges->entryList) {
					if (!entry || !entry->object) {
						continue;
					}
					auto* obj = entry->object;
					if (std::find(seen.begin(), seen.end(), obj) != seen.end()) {
						continue;
					}
					seen.push_back(obj);

					const auto count = CountOf(invChanges, obj, a_predicate);
					if (count > 0) {
						a_callback(obj, count);
					}
				}
			}

			// Objects only present in the record's static template (never
			// touched yet, so entryList has no delta for them). The template
			// itself carries no quest-item state, so a_predicate only matters
			// once a delta exists for that object.
			if (auto* baseContainer = a_container->GetContainer()) {
				baseContainer->ForEachContainerObject([&](RE::ContainerObject& a_entry) {
					if (a_entry.obj && std::find(seen.begin(), seen.end(), a_entry.obj) == seen.end()) {
						seen.push_back(a_entry.obj);

						const auto count = invChanges
							? CountOf(invChanges, a_entry.obj, a_predicate)
							: (a_entry.count > 0 ? static_cast<std::uint32_t>(a_entry.count) : 0);
						if (count > 0) {
							a_callback(a_entry.obj, count);
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
		}
	}

	void EnumerateContainerContents(RE::TESObjectREFR* a_container,
		const std::function<void(RE::TESBoundObject*, std::uint32_t)>& a_callback)
	{
		EnumerateImpl(a_container, a_callback, &AcceptAny);
	}

	void EnumerateNonQuestContainerContents(RE::TESObjectREFR* a_container,
		const std::function<void(RE::TESBoundObject*, std::uint32_t)>& a_callback)
	{
		EnumerateImpl(a_container, a_callback, &RejectQuestObjects);
	}

	void EnumerateDepositEligibleContents(RE::TESObjectREFR* a_container, RE::TESBoundObject* a_goldObject,
		bool a_includeGold, const std::function<void(RE::TESBoundObject*, std::uint32_t)>& a_callback)
	{
		if (!a_container) {
			return;
		}

		// Cannot use RE::InventoryEntryData::IsQuestObject/IsFavorited/
		// IsWorn (or RE::InventoryChanges::GetCount with a predicate built
		// on them) here: a single InventoryEntryData node can bundle
		// SEVERAL physical copies of the same object together via a LIST
		// of RE::ExtraDataList entries (`extraLists`), one per copy that
		// carries distinct extra data (worn, quest-flagged, etc.) - all
		// three of those methods just answer "does ANY copy in this stack
		// have this flag", not "how many". With one worn Steel Armor and
		// one spare, IsWorn returns true for the WHOLE entry and the
		// spare, otherwise-eligible copy is silently excluded along with
		// it (confirmed by an regression report: a container already held
		// the item, but a spare unequipped copy never moved). Fixed by
		// walking `extraLists` directly and subtracting only the UNITS
		// that are actually excluded (RE::ExtraCount on that specific
		// RE::ExtraDataList, or 1 if absent) from the entry's total
		// countDelta - a plain, untagged copy is always eligible, and only
		// the specific tagged copies that match an exclusion are removed.
		std::unordered_map<RE::TESBoundObject*, std::int64_t> eligibleCounts;
		std::unordered_set<RE::TESBoundObject*> touchedByDelta;

		auto* invChanges = a_container->GetInventoryChanges();
		if (invChanges && invChanges->entryList) {
			for (const auto* entry : *invChanges->entryList) {
				if (!entry || !entry->object) {
					continue;
				}
				touchedByDelta.insert(entry->object);

				// Gold has no meaningful per-copy worn/favorited/quest
				// state - excluded at the whole-entry level, same as
				// before.
				if (!a_includeGold && a_goldObject && entry->object == a_goldObject) {
					continue;
				}

				std::int64_t excludedUnits = 0;
				if (entry->extraLists) {
					// RE::ExtraDataList::HasQuestObjectAlias is not const
					// (unlike HasType<T>) - `xList` must stay a non-const
					// pointer even though `entry` itself is read-only here.
					for (auto* xList : *entry->extraLists) {
						if (!xList) {
							continue;
						}
						// HasQuestObjectAlias covers IsQuestObject;
						// ExtraHotkey covers both "hotkey assigned" and
						// this CommonLibSSE-NG fork's IsFavorited, which
						// is itself implemented as an ExtraHotkey check
						// - checked directly here instead
						// of through either wrapper.
						const bool excluded = xList->HasQuestObjectAlias() || xList->HasType<RE::ExtraWorn>() ||
											   xList->HasType<RE::ExtraWornLeft>() || xList->HasType<RE::ExtraHotkey>();
						if (excluded) {
							excludedUnits += UnitsInExtraList(xList);
						}
					}
				}

				const auto eligibleUnits = entry->countDelta - excludedUnits;
				if (eligibleUnits > 0) {
					eligibleCounts[entry->object] += eligibleUnits;
				}
			}
		}

		// Same static-template merge EnumerateImpl does above - objects
		// with no entryList delta at all carry no equip/favorite/hotkey/
		// quest state to filter on, only the gold check still applies.
		if (auto* baseContainer = a_container->GetContainer()) {
			baseContainer->ForEachContainerObject([&](RE::ContainerObject& a_entry) {
				if (a_entry.obj && !touchedByDelta.contains(a_entry.obj) &&
					(a_includeGold || !a_goldObject || a_entry.obj != a_goldObject)) {
					eligibleCounts[a_entry.obj] += a_entry.count;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}

		for (const auto& [object, count] : eligibleCounts) {
			if (count > 0) {
				a_callback(object, static_cast<std::uint32_t>(count));
			}
		}
	}

	std::uint32_t QueryContainerCount(RE::TESObjectREFR* a_container, RE::TESBoundObject* a_object)
	{
		if (!a_container || !a_object) {
			return 0;
		}
		return CountOf(a_container->GetInventoryChanges(), a_object, &AcceptAny);
	}

	std::uint32_t QueryNonQuestItemCount(RE::TESObjectREFR* a_container, RE::TESBoundObject* a_object)
	{
		if (!a_container || !a_object) {
			return 0;
		}
		return CountOf(a_container->GetInventoryChanges(), a_object, &RejectQuestObjects);
	}
}
