// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Detect activation of the three summoned Dwemer automaton base forms.
// Activation opens the dedicated panel instead of performing a deposit on cast.

#pragma once

#include "AutomatonSummonWatcher.h"

#include "RE/B/BSTEvent.h"

#include <optional>

namespace RE
{
	struct TESActivateEvent;
	class TESObjectREFR;
}

namespace DwemerLogistics::EngineBound
{
	// NPC_ EncDwarvenSpider01 / EncDwarvenSphere01 / EncDwarvenCenturion01
	// (Skyrim.esm) - confirmed real by reading the master file directly this
	// session, same plain non-leveled "encounter"
	// actor category the automaton has always used (originally just
	// EncDwarvenSphere01 for the single pre- tier).
	constexpr std::uint32_t kAutomatonNpcFormIDs[3] = { 0x0010EC86, 0x0010EC89, 0x0010F9B9 };

	// nullopt if a_ref's base object does not match any of the 3 automaton
	// templates.
	std::optional<AutomatonTier> TierForAutomatonBaseObject(RE::TESObjectREFR* a_ref);

	class AutomatonActivation : public RE::BSTEventSink<RE::TESActivateEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESActivateEvent* a_event, RE::BSTEventSource<RE::TESActivateEvent>*) override;

		// Returns and clears the most recent pending activation, if any -
		// call once per frame from Core::UIModule.
		std::optional<AutomatonTier> TakeActivation();

	private:
		std::optional<AutomatonTier> m_pendingActivation;
	};
}
