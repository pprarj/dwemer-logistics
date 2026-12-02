// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure FIFO crafting state machine driven by elapsed real time.
// Execution and side effects belong to the engine-bound callbacks; no offline production.

#include "CraftQueue.h"

#include <algorithm>

namespace DwemerLogistics::Engine
{
	CraftQueue::CraftQueue(double secondsPerUnit) :
		m_secondsPerUnit(secondsPerUnit > 0.0 ? secondsPerUnit : 0.001)
	{}

	std::size_t CraftQueue::Enqueue(Recipe recipe, std::uint32_t quantity)
	{
		CraftOrder order;
		order.id = m_nextOrderId++;
		order.recipe = std::move(recipe);
		order.quantityRequested = quantity;
		order.quantityCompleted = 0;

		const std::size_t id = order.id;
		m_orders.push_back(std::move(order));
		return id;
	}

	bool CraftQueue::Cancel(std::size_t orderId)
	{
		const auto it = std::find_if(m_orders.begin(), m_orders.end(),
			[orderId](const CraftOrder& order) { return order.id == orderId; });

		if (it == m_orders.end()) {
			return false;
		}

		m_orders.erase(it);
		return true;
	}

	void CraftQueue::Pause() { m_paused = true; }

	void CraftQueue::Resume() { m_paused = false; }

	bool CraftQueue::HasMaterials(const CraftOrder& order, const AvailabilityFn& availability)
	{
		for (const auto& ingredient : order.recipe.ingredients) {
			if (availability(ingredient.item) < ingredient.count) {
				return false;
			}
		}
		return true;
	}

	CraftQueue::TickOutcome CraftQueue::Tick(double deltaSeconds,
		const AvailabilityFn& availability,
		const ConsumeFn& consume,
		const ProduceFn& produce)
	{
		TickOutcome outcome;

		if (m_paused || m_orders.empty()) {
			return outcome;
		}

		// Do not accumulate time while blocked: otherwise a long stretch spent
		// without materials would let the queue "catch up" by producing many
		// units the instant materials reappear, which is not the intended
		// behavior of a real-time production interval.
		if (!HasMaterials(m_orders.front(), availability)) {
			outcome.blockedByMaterials = true;
			return outcome;
		}

		m_accumulated += deltaSeconds;

		while (m_accumulated >= m_secondsPerUnit) {
			if (m_orders.empty()) {
				outcome.queueDrained = true;
				break;
			}

			CraftOrder& order = m_orders.front();

			if (!HasMaterials(order, availability)) {
				outcome.blockedByMaterials = true;
				break;
			}

			for (const auto& ingredient : order.recipe.ingredients) {
				consume(ingredient.item, ingredient.count);
			}
			produce(order.recipe, order.recipe.resultCount);

			order.quantityCompleted += 1;
			outcome.unitProduced = true;
			m_accumulated -= m_secondsPerUnit;

			if (order.IsComplete()) {
				m_orders.pop_front();
				outcome.orderCompleted = true;
				if (m_orders.empty()) {
					outcome.queueDrained = true;
				}
			}
		}

		return outcome;
	}
}
