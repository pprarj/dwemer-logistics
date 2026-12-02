// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Zero-transfer inventory view: player first, then containers by distance.
// Mutations and eligibility are supplied by the engine-bound adapter.

#pragma once

#include "ItemRef.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace DwemerLogistics::Engine
{
	struct InventorySource
	{
		// 0 for the player; a resolved container formID otherwise.
		std::uint32_t sourceFormID = 0;
		bool isPlayer = false;
		// 0 for the player (always "closest"); real distance otherwise.
		float distance = 0.0f;
	};

	class VirtualInventory
	{
	public:
		// Records (or replaces) how many units of `item` a given source
		// currently holds. Call once per (item, source) pair when building a
		// fresh snapshot; calling again for the same pair replaces the count
		// rather than adding to it, so a stale snapshot can be rebuilt in
		// place without first clearing it.
		void SetStock(const ItemRef& item, const InventorySource& source, std::uint32_t count);

		void Clear();

		// Sum of all recorded stock for this item, across every source.
		std::uint32_t Available(const ItemRef& item) const;

		// Every distinct item with any recorded stock (count > 0) in any
		// source. Available/PlanConsumption answer "how much of a KNOWN
		// item" - this is the one query that answers "what items exist at
		// all", needed by UI code that has to list candidates (e.g. the
		// alchemy panel's ingredient picker) rather than check a single
		// already-known item.
		std::vector<ItemRef> KnownItems() const;

		struct ConsumeStep
		{
			InventorySource source;
			std::uint32_t count = 0;
		};

		// Plans how to satisfy `neededCount` units of `item`: player stock
		// first, then containers in ascending distance order (ties broken by
		// formID for determinism). Returns std::nullopt without planning
		// anything if the total available is less than neededCount - callers
		// must never partially consume a recipe's ingredient.
		std::optional<std::vector<ConsumeStep>> PlanConsumption(const ItemRef& item, std::uint32_t neededCount) const;

		// Applies a previously-planned consumption to this snapshot (i.e.
		// decrements the matching entries). Used so tests - and the
		// EngineBound layer, once it exists - can keep the snapshot in sync
		// across multiple units produced in the same Tick without re-reading
		// the whole inventory from the game each time.
		void ApplyConsumption(const ItemRef& item, const std::vector<ConsumeStep>& plan);

	private:
		struct StockEntry
		{
			ItemRef item;
			InventorySource source;
			std::uint32_t count = 0;
		};

		std::vector<StockEntry> m_entries;
	};
}
