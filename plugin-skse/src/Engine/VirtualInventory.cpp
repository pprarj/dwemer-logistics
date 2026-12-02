// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Zero-transfer inventory view: player first, then containers by distance.
// Mutations and eligibility are supplied by the engine-bound adapter.

#include "VirtualInventory.h"

#include <algorithm>

namespace DwemerLogistics::Engine
{
	void VirtualInventory::SetStock(const ItemRef& item, const InventorySource& source, std::uint32_t count)
	{
		for (auto& entry : m_entries) {
			if (entry.item == item && entry.source.sourceFormID == source.sourceFormID &&
				entry.source.isPlayer == source.isPlayer) {
				entry.source = source;
				entry.count = count;
				return;
			}
		}
		m_entries.push_back(StockEntry{ item, source, count });
	}

	void VirtualInventory::Clear() { m_entries.clear(); }

	std::uint32_t VirtualInventory::Available(const ItemRef& item) const
	{
		std::uint32_t total = 0;
		for (const auto& entry : m_entries) {
			if (entry.item == item) {
				total += entry.count;
			}
		}
		return total;
	}

	std::vector<ItemRef> VirtualInventory::KnownItems() const
	{
		std::vector<ItemRef> result;
		for (const auto& entry : m_entries) {
			if (entry.count == 0) {
				continue;
			}
			if (std::find(result.begin(), result.end(), entry.item) == result.end()) {
				result.push_back(entry.item);
			}
		}
		return result;
	}

	std::optional<std::vector<VirtualInventory::ConsumeStep>> VirtualInventory::PlanConsumption(
		const ItemRef& item, std::uint32_t neededCount) const
	{
		std::vector<const StockEntry*> matches;
		std::uint32_t total = 0;
		for (const auto& entry : m_entries) {
			if (entry.item == item && entry.count > 0) {
				matches.push_back(&entry);
				total += entry.count;
			}
		}

		if (total < neededCount) {
			return std::nullopt;
		}

		// player inventory first, then containers by
		// ascending distance. Ties broken by formID for determinism -
		// PlanConsumption must not depend on m_entries' insertion order.
		std::stable_sort(matches.begin(), matches.end(), [](const StockEntry* a, const StockEntry* b) {
			if (a->source.isPlayer != b->source.isPlayer) {
				return a->source.isPlayer;  // player sorts first
			}
			if (a->source.distance != b->source.distance) {
				return a->source.distance < b->source.distance;
			}
			return a->source.sourceFormID < b->source.sourceFormID;
		});

		std::vector<ConsumeStep> plan;
		std::uint32_t remaining = neededCount;
		for (const auto* entry : matches) {
			if (remaining == 0) {
				break;
			}
			const std::uint32_t take = std::min(remaining, entry->count);
			if (take > 0) {
				plan.push_back(ConsumeStep{ entry->source, take });
				remaining -= take;
			}
		}

		return plan;
	}

	void VirtualInventory::ApplyConsumption(const ItemRef& item, const std::vector<ConsumeStep>& plan)
	{
		for (const auto& step : plan) {
			for (auto& entry : m_entries) {
				if (entry.item == item && entry.source.sourceFormID == step.source.sourceFormID &&
					entry.source.isPlayer == step.source.isPlayer) {
					entry.count -= std::min(entry.count, step.count);
					break;
				}
			}
		}
	}
}
