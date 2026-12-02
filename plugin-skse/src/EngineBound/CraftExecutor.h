// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Game-thread recipe execution from the zero-transfer virtual inventory.
// Consume player inventory first, then eligible containers by distance; grant engine recipe XP.

#pragma once

#include "Engine/CraftQueue.h"
#include "SkillMapping.h"

#include <unordered_map>

namespace RE
{
	class BGSKeyword;
}

namespace DwemerLogistics::Engine
{
	class VirtualInventory;
}

namespace DwemerLogistics::EngineBound
{
	class CraftExecutor
	{
	public:
		// Initialize after SkillMapping and before Enqueue/Tick. The configured default
		// is 0.35 real seconds per unit.
		void Initialize(SkillMapping* a_skillMapping, double a_secondsPerUnit = 0.35);

		// a_benchKeywordForm is the form the recipe was fetched under (see
		// RecipeCatalog::RecipesForBench) - kept per-order only to know which
		// skill to credit on completion; never used for matching again.
		std::size_t Enqueue(Engine::Recipe a_recipe, std::uint32_t a_quantity, RE::BGSKeyword* a_benchKeywordForm);

		bool Cancel(std::size_t a_orderId);

		void Pause();
		void Resume();
		bool IsEmpty() const { return m_queue.IsEmpty(); }

		// Applies a config change live (settings page) -
		// affects units not yet produced, never loses in-flight progress.
		void SetSecondsPerUnit(double a_secondsPerUnit) { m_queue.SetSecondsPerUnit(a_secondsPerUnit); }

		const Engine::CraftQueue& Queue() const { return m_queue; }

		// Advances production by a_deltaSeconds, drawing materials from
		// a_virtualInventory (player first, then containers by ascending
		// distance -) instead of only the player's own
		// inventory. The caller is responsible for keeping
		// a_virtualInventory reasonably fresh (Core::UIModule rebuilds it
		// the same way the Alchemy tab already does), for only calling
		// this while the player is within the station's radius, and for
		// calling Pause/Resume as that changes (:
		// "sem producao offline").
		void Tick(double a_deltaSeconds, Engine::VirtualInventory& a_virtualInventory);

	private:
		Engine::CraftQueue m_queue;
		SkillMapping* m_skillMapping = nullptr;
		std::unordered_map<std::size_t, RE::BGSKeyword*> m_orderBenchKeyword;
	};
}
