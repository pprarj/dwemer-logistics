// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Observe automaton summon spell events and resolve their tier.

#pragma once

#include "RE/B/BSTEvent.h"

#include <array>
#include <cstdint>
#include <string>

namespace RE
{
	struct TESMagicEffectApplyEvent;
}

namespace DwemerLogistics::EngineBound
{
	enum class AutomatonTier
	{
		kTier1,  // Apprentice, Dwarven Spider, small compartment
		kTier2,  // Adept, Dwarven Sphere, large compartment
		kTier3,  // Expert, Dwarven Centurion, global distribution, no compartment
		kCount
	};

	class AutomatonSummonWatcher : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
	{
	public:
		// Resolved base IDs were checked against Skyrim.esm records; no guessed IDs.
		static constexpr const char* kMagicEffectEditorIDs[3] = {
			"DLG_AutomatonSummonEffect_T1",
			"DLG_AutomatonSummonEffect_T2",
			"DLG_AutomatonSummonEffect_T3",
		};
		static constexpr std::uint32_t kMagicEffectLocalFormIDs[3] = { 0x800, 0x803, 0x806 };
		static constexpr const char* kPluginFileName = "DwemerLogistics.esl";

		// Call once from Core::AutomatonModule::OnDataLoaded, before the
		// sink is registered with RE::ScriptEventSourceHolder. Resolves all
		// 3 tiers' magic effects; any that fail to resolve stay unresolved
		// (logged, never a hard failure -).
		void Initialize();

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESMagicEffectApplyEvent* a_event, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override;

		[[nodiscard]] bool IsResolved(AutomatonTier a_tier) const;
		[[nodiscard]] bool IsAnyResolved() const;

		// Result text of the most recently cast tier, for display in
		// Core::UIModule's Settings tab (diagnostic only now - removed
		// the actual deposit-on-cast behavior).
		[[nodiscard]] const std::string& LastResult() const { return m_lastResult; }

	private:
		std::array<std::uint32_t, 3> m_magicEffectFormIDs{};
		std::string m_lastResult;
	};
}
