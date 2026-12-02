// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Live inventory counts and transfer eligibility. Protect quest items, equipped
// items, favorites and hotkey-assigned items; handle ExtraContainerChanges-only entries.

#pragma once

#include <cstdint>
#include <functional>

namespace RE
{
	class TESObjectREFR;
	class TESBoundObject;
}

namespace DwemerLogistics::EngineBound
{
	// Calls a_callback(object, currentCount) once per distinct TESBoundObject
	// currently in a_container's live inventory. currentCount is always > 0
	// (zero-count entries are never reported).
	void EnumerateContainerContents(RE::TESObjectREFR* a_container,
		const std::function<void(RE::TESBoundObject*, std::uint32_t)>& a_callback);

	// Same as EnumerateContainerContents, but excludes quest-flagged stacks
	// from every reported count - used to
	// populate Engine::VirtualInventory (VirtualInventorySync::Rebuild), so
	// a quest item sitting in the player's inventory or a registered
	// container is never counted as available material for a craft that
	// would go on to remove it.
	void EnumerateNonQuestContainerContents(RE::TESObjectREFR* a_container,
		const std::function<void(RE::TESBoundObject*, std::uint32_t)>& a_callback);

	// Convenience single-object query using the same merge logic.
	std::uint32_t QueryContainerCount(RE::TESObjectREFR* a_container, RE::TESBoundObject* a_object);

	// Same as QueryContainerCount, but excludes quest-flagged stacks from the
	// total - the same filter CraftExecutor uses for the player's inventory
	// (: quest items are never moved). Used by
	// Router before forwarding a deposited stack, so a quest item that ended
	// up in a router container (however that happened) is never the one
	// physically moved out of it.
	std::uint32_t QueryNonQuestItemCount(RE::TESObjectREFR* a_container, RE::TESBoundObject* a_object);

	// proximity-deposit exclusion filter: excludes quest-flagged,
	// worn (equipped), and favorited stacks - RE::InventoryEntryData::
	// IsQuestObject/IsFavorited/IsWorn, each confirmed to have a real,
	// linkable implementation in this CommonLibSSE-NG fork's own source
	// (unlike CanItemBeTaken, declared in the header but never implemented
	// anywhere in the fork - do not use it, it fails to link) - and any
	// stack carrying an RE::ExtraHotkey (assigned to a hotkey slot) -
	// "com hotkey atribuida" in. a_goldObject, if non-null, is
	// also excluded unless a_includeGold is true (: "ouro (opcao,
	// default nao mover)") - pass nullptr for a_goldObject to skip the gold
	// check entirely (e.g. RE::BGSDefaultObjectManager not ready yet).
	//
	// (regression report): does NOT reuse
	// RE::InventoryChanges::GetCount(object, predicate) the way
	// QueryContainerCount/QueryNonQuestItemCount above do - GetCount only
	// inspects the FIRST entryList node matching a given object, so when a
	// player carries two copies of the same item in different states (e.g.
	// one worn, one not - two separate InventoryEntryData nodes), it can
	// report the whole object as ineligible if the wrong node happens to
	// come first, silently hiding an otherwise-eligible spare copy from the
	// caller entirely. This function instead sums every matching entry that
	// individually passes the filter, so a worn copy and a spare copy of
	// the same item are never conflated.
	void EnumerateDepositEligibleContents(RE::TESObjectREFR* a_container, RE::TESBoundObject* a_goldObject,
		bool a_includeGold, const std::function<void(RE::TESBoundObject*, std::uint32_t)>& a_callback);
}
