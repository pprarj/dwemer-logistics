// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Summoned automaton lifecycle, persistent compartment and runtime tome distribution.

#include "AutomatonModule.h"

#include "EngineBound/TomeDistribution.h"

#include "RE/S/ScriptEventSourceHolder.h"
#include "RE/T/TESActivateEvent.h"
#include "RE/T/TESContainerChangedEvent.h"
#include "RE/T/TESMagicEffectApplyEvent.h"

namespace DwemerLogistics::Core::AutomatonModule
{
	namespace
	{
		EngineBound::AutomatonSummonWatcher g_summonWatcher;
		EngineBound::AutomatonActivation g_activation;
		EngineBound::AutomatonStash g_stash;
	}

	void OnDataLoaded()
	{
		g_summonWatcher.Initialize();
		RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESMagicEffectApplyEvent>(&g_summonWatcher);
		RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESActivateEvent>(&g_activation);

		g_stash.Initialize();
		RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESContainerChangedEvent>(&g_stash);

		EngineBound::TomeDistribution::InjectIntoVanillaLeveledLists();

		spdlog::info("AutomatonModule: Module D ready (3 tiers) - "
					 "summon watcher {}, compartment {}.",
			g_summonWatcher.IsAnyResolved() ? "armed" : "INERT (no tier's magic effect found - see log above)",
			g_stash.IsBaseObjectResolved() ? "available" : "INERT (stash CONT not found - see log above)");
	}

	void OnGameSaved(SKSE::SerializationInterface* a_intfc) { g_stash.SaveToCoSave(a_intfc); }
	void OnLoadBegin() { g_stash.BeginCoSaveLoad(); }
	void OnLoadRecord(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length)
	{
		g_stash.ReadCoSaveRecord(a_intfc, a_version, a_length);
	}
	void OnLoadEnd() { g_stash.EndCoSaveLoad(); }
	std::uint32_t CoSaveRecordType() { return EngineBound::AutomatonStash::CoSaveRecordType(); }
	void OnRevert() { g_stash.OnRevert(); }

	EngineBound::AutomatonSummonWatcher& GetSummonWatcher() { return g_summonWatcher; }
	EngineBound::AutomatonActivation& GetActivation() { return g_activation; }
	EngineBound::AutomatonStash& GetStash() { return g_stash; }
}
