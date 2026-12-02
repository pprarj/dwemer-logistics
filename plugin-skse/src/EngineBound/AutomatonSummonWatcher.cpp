// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Observe automaton summon spell events and resolve their tier.

#include "AutomatonSummonWatcher.h"

#include "RE/E/EffectSetting.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESMagicEffectApplyEvent.h"

#include <format>

namespace DwemerLogistics::EngineBound
{
	namespace
	{
		const char* TierLabel(AutomatonTier a_tier)
		{
			switch (a_tier) {
			case AutomatonTier::kTier1: return "Tier 1";
			case AutomatonTier::kTier2: return "Tier 2";
			case AutomatonTier::kTier3: return "Tier 3";
			default: return "unknown tier";
			}
		}
	}

	void AutomatonSummonWatcher::Initialize()
	{
		auto* dataHandler = RE::TESDataHandler::GetSingleton();

		for (std::size_t i = 0; i < 3; ++i) {
			RE::EffectSetting* mgef = dataHandler
				? dataHandler->LookupForm<RE::EffectSetting>(kMagicEffectLocalFormIDs[i], kPluginFileName)
				: nullptr;
			bool resolvedByLocalFormID = mgef != nullptr;

			if (!mgef) {
				mgef = RE::TESForm::LookupByEditorID<RE::EffectSetting>(kMagicEffectEditorIDs[i]);
			}
			m_magicEffectFormIDs[i] = mgef ? mgef->GetFormID() : 0;

			if (mgef) {
				spdlog::info("AutomatonSummonWatcher: resolved '{}' to formID {:#010x} via {}.",
					kMagicEffectEditorIDs[i], m_magicEffectFormIDs[i],
					resolvedByLocalFormID ? "TESDataHandler::LookupForm (local form ID)" : "LookupByEditorID (fallback)");
			} else {
				spdlog::warn("AutomatonSummonWatcher: could not resolve '{}' (local form ID {:#05x} in '{}', "
							 "then EditorID) - that tier will not be castable/usable until this resolves.",
					kMagicEffectEditorIDs[i], kMagicEffectLocalFormIDs[i], kPluginFileName);
			}
		}
	}

	RE::BSEventNotifyControl AutomatonSummonWatcher::ProcessEvent(
		const RE::TESMagicEffectApplyEvent* a_event, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*)
	{
		if (!a_event) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || a_event->caster.get() != player) {
			// Not the player's own cast - never react to anyone else's.
			return RE::BSEventNotifyControl::kContinue;
		}

		for (std::size_t i = 0; i < 3; ++i) {
			if (m_magicEffectFormIDs[i] != 0 && a_event->magicEffect == m_magicEffectFormIDs[i]) {
				const auto tier = static_cast<AutomatonTier>(i);
				m_lastResult = std::format("summoned ({}).", TierLabel(tier));
				spdlog::info("AutomatonSummonWatcher: player cast the {} automaton summon spell.", TierLabel(tier));
				break;
			}
		}

		return RE::BSEventNotifyControl::kContinue;
	}

	bool AutomatonSummonWatcher::IsResolved(AutomatonTier a_tier) const
	{
		const auto index = static_cast<std::size_t>(a_tier);
		return index < m_magicEffectFormIDs.size() && m_magicEffectFormIDs[index] != 0;
	}

	bool AutomatonSummonWatcher::IsAnyResolved() const
	{
		for (const auto formID : m_magicEffectFormIDs) {
			if (formID != 0) {
				return true;
			}
		}
		return false;
	}
}
