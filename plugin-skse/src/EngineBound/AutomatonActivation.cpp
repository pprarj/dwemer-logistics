// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Detect activation of the three summoned Dwemer automaton base forms.
// Activation opens the dedicated panel instead of performing a deposit on cast.

#include "AutomatonActivation.h"

#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESActivateEvent.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

namespace DwemerLogistics::EngineBound
{
	std::optional<AutomatonTier> TierForAutomatonBaseObject(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return std::nullopt;
		}
		auto* base = a_ref->GetBaseObject();
		if (!base) {
			return std::nullopt;
		}
		const auto baseFormID = base->GetFormID();
		for (std::size_t i = 0; i < 3; ++i) {
			if (baseFormID == kAutomatonNpcFormIDs[i]) {
				return static_cast<AutomatonTier>(i);
			}
		}
		return std::nullopt;
	}

	RE::BSEventNotifyControl AutomatonActivation::ProcessEvent(
		const RE::TESActivateEvent* a_event, RE::BSTEventSource<RE::TESActivateEvent>*)
	{
		if (!a_event) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || a_event->actionRef.get() != player) {
			// Only the player activating something opens the panel - never
			// react to another actor's activation of the automaton.
			return RE::BSEventNotifyControl::kContinue;
		}

		if (const auto tier = TierForAutomatonBaseObject(a_event->objectActivated.get())) {
			m_pendingActivation = tier;
			spdlog::info("AutomatonActivation: player activated a Dwemer Logistic automaton (tier index {}).",
				static_cast<int>(*tier));
		}

		return RE::BSEventNotifyControl::kContinue;
	}

	std::optional<AutomatonTier> AutomatonActivation::TakeActivation()
	{
		auto result = m_pendingActivation;
		m_pendingActivation.reset();
		return result;
	}
}
