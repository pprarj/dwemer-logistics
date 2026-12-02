// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure FIFO crafting state machine driven by elapsed real time.
// Execution and side effects belong to the engine-bound callbacks; no offline production.

#pragma once

#include "Recipe.h"

#include <cstddef>
#include <deque>
#include <functional>

namespace DwemerLogistics::Engine
{
	struct CraftOrder
	{
		std::size_t id = 0;
		Recipe recipe;
		std::uint32_t quantityRequested = 0;
		std::uint32_t quantityCompleted = 0;

		bool IsComplete() const { return quantityCompleted >= quantityRequested; }
	};

	class CraftQueue
	{
	public:
		// Returns how many units of the given item are currently available
		// (player inventory in pure logic; player + registered containers via the
		// Module C virtual inventory from Fase 2 onward).
		using AvailabilityFn = std::function<std::uint32_t(const ItemRef&)>;

		// Removes the given count of the item from wherever it was sourced.
		// Called once per ingredient, immediately before Produce for the same
		// unit - never before availability has been re-confirmed for that unit
		// (: never remove before the corresponding add
		// is guaranteed to happen in the same step).
		using ConsumeFn = std::function<void(const ItemRef& item, std::uint32_t count)>;

		// Grants the result of one produced unit. The EngineBound layer is
		// responsible for adding the item to the player inventory AND for the
		// side effects of (XP, Story Manager event,
		// stats, sound) - CraftQueue itself only tracks progress.
		using ProduceFn = std::function<void(const Recipe& recipe, std::uint32_t unitCount)>;

		explicit CraftQueue(double secondsPerUnit = 0.35);

		// Changing secondsPerUnit preserves accumulated progress on the in-flight unit.
		void SetSecondsPerUnit(double secondsPerUnit) { m_secondsPerUnit = secondsPerUnit; }

		// Adds an order to the back of the FIFO. Returns the order's stable id
		// (used for Cancel and for UI selection), independent of its position
		// in the queue.
		std::size_t Enqueue(Recipe recipe, std::uint32_t quantity);

		// Removes the order with the given id, wherever it sits in the queue.
		// Returns false if no such order exists. Cancelling the in-progress
		// order only forfeits its own un-produced units; ingredients already
		// consumed for completed units are not refunded (nothing is lost,
		// since consumption only ever happens atomically with production).
		bool Cancel(std::size_t orderId);

		void Pause();
		void Resume();
		bool IsPaused() const { return m_paused; }
		bool IsEmpty() const { return m_orders.empty(); }

		// Front = currently-producing order. Exposed for the ImGui panel.
		const std::deque<CraftOrder>& Orders() const { return m_orders; }

		struct TickOutcome
		{
			bool unitProduced = false;
			bool orderCompleted = false;
			bool queueDrained = false;
			bool blockedByMaterials = false;
		};

		// Advances by deltaSeconds of real time. A no-op while paused or empty.
		// May produce more than one unit if deltaSeconds spans multiple
		// intervals (e.g. a frame hitch), re-checking availability before each
		// unit. Stops (without discarding the fractional remainder) the moment
		// materials run out, so production resumes exactly where it left off
		// once the missing ingredient reappears in the virtual inventory.
		TickOutcome Tick(double deltaSeconds,
			const AvailabilityFn& availability,
			const ConsumeFn& consume,
			const ProduceFn& produce);

	private:
		static bool HasMaterials(const CraftOrder& order, const AvailabilityFn& availability);

		double m_secondsPerUnit;
		double m_accumulated = 0.0;
		bool m_paused = false;
		std::deque<CraftOrder> m_orders;
		std::size_t m_nextOrderId = 1;
	};
}
