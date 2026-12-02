// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Proximity and Tier 3 global deposits through the shared destination resolver.
// Snapshot inventory before mutation and report per-item exclusion or transfer reasons.

#pragma once

#include <cstdint>
#include <string>

namespace DwemerLogistics::EngineBound
{
	class ContainerRegistry;

	namespace DepositAction
	{
		// Moves eligible items from the player's inventory into registered
		// containers within a_radius, resolving each item's destination via
		// Engine::AmbiguityResolver (same tie-break order Router.cpp uses).
		// a_maxItemsTotal caps the total unit count moved across the whole
		// call (Engine::SafetyConfig::maxItemsPerOperation,
		// 6 item 5) - deposit stops picking new items once the budget is
		// spent, never partially moves past it mid-stack, and reports any
		// item type actual movement was cut off for.
		// Never throws; always returns a short human-readable summary for
		// the caller to log (: no destructive move without
		// a prior log of what will move).
		std::string RunProximityDeposit(
			ContainerRegistry& a_registry, float a_radius, bool a_includeGold, std::uint32_t a_maxItemsTotal);

		// does any registered container resolve
		// (EngineBound::CellProximity::ComparableDistance, same "different
		// interior cells are never comparable" rule RunProximityDeposit
		// itself uses) within a_radius of the player right now? Used by the
		// Tier 1/2 automaton panel to hide/disable its "Organize my
		// inventory" button (: it now runs RunProximityDeposit, the
		// SAME configured-container deposit the hotkey does, same-cell
		// only - Tier 3 is the only exclusive-global tier,) instead of
		// letting the player press a button that can never do anything in,
		// say, the middle of a dungeon with no registered container
		// anywhere nearby.
		bool AnyContainerInRange(ContainerRegistry& a_registry, float a_radius);

		// the Tier 3 automaton's "Organize my
		// inventory" action - the mod's core feature, remote distribution.
		// Considers every registered container with
		// Engine::ContainerConfig::globallyAvailable == true, at ANY
		// distance/cell (EngineBound::CellProximity is never consulted as a
		// cutoff here - only as a tie-break input, same "not comparable ->
		// worst case" treatment Router.cpp already uses), resolved through
		// the same Engine::AmbiguityResolver every other resolution path in
		// this project already uses. Never called by the manual hotkey or
		// the Tier 1/2 automaton - confirmed exclusive Tier 3 benefit
		// (see ContainerConfig::globallyAvailable's own doc comment).
		std::string RunGlobalDeposit(ContainerRegistry& a_registry, bool a_includeGold, std::uint32_t a_maxItemsTotal);
	}
}
