// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Tier 1/2 persistent personal compartment, separate from registered routing targets.
// Spawn lazily and restore its identity from its own co-save record.

#pragma once

#include "RE/B/BSTEvent.h"

#include <cstdint>
#include <string>

namespace RE
{
	class TESObjectREFR;
	class PlayerCharacter;
	struct TESContainerChangedEvent;
}

namespace SKSE
{
	class SerializationInterface;
}

namespace DwemerLogistics::EngineBound
{
	class AutomatonStash : public RE::BSTEventSink<RE::TESContainerChangedEvent>
	{
	public:
		// Call once from Core::AutomatonModule::OnDataLoaded. Resolves the
		// DLG_AutomatonStash CONT base object (TESDataHandler::LookupForm by
		// local form ID first, EditorID fallback - same robust pattern
		// established for the automaton's magic effects).
		void Initialize();

		[[nodiscard]] bool IsBaseObjectResolved() const { return m_stashBaseObject != nullptr; }

		// Returns the stash reference, creating it (spawned at a_near's
		// position, forcePersist=true) the first time this is ever called
		// with no existing stash. nullptr only if the base object never
		// resolved or a_near is null.
		RE::TESObjectREFR* EnsureExists(RE::TESObjectREFR* a_near);

		// Sum of GetWeight * count across every item currently in the
		// stash - 0 if the stash does not exist yet.
		[[nodiscard]] float CurrentWeight() const;

		// "Show me your compartment": spawns the stash if needed (at
		// a_player's position) and opens the real vanilla container swap
		// menu on it via TESObjectREFR::ActivateRef, so the player picks
		// items in both directions themselves exactly like any other chest
		// - the custom ImGui take-only list this replaced had no way to
		// select from the player's own inventory. Works even though the
		// stash is Disable'd (ActivateRef is a direct API call, not a
		// world-proximity activation, same "hidden storage chest" trick
		// Disable itself relies on). Returns false if the stash could not
		// be reached (nothing to show).
		bool OpenCompartmentMenu(RE::PlayerCharacter* a_player);

		void SaveToCoSave(SKSE::SerializationInterface* a_intfc) const;

		// the compartment's load is driven by ONE loop in plugin.cpp that
		// dispatches by record type; this class never walks the SKSE cursor
		// itself (it used to, and ContainerRegistry's own loop had already
		// consumed its 'DLAS' record by then).
		static std::uint32_t CoSaveRecordType();
		void BeginCoSaveLoad();
		void ReadCoSaveRecord(SKSE::SerializationInterface* a_intfc, std::uint32_t version, std::uint32_t length);
		void EndCoSaveLoad();
		void OnRevert();

		// One info line per item that enters or leaves the compartment (form,
		// count, other container) - diagnostic, the only way to read what
		// the vanilla container menu moved.
		RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event,
			RE::BSTEventSource<RE::TESContainerChangedEvent>* a_eventSource) override;

	private:
		bool m_loadSawRecord = false;
		RE::TESBoundObject* m_stashBaseObject = nullptr;
		std::uint32_t m_stashFormID = 0;  // 0 = no stash created yet this playthrough
	};
}
