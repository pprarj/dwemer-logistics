// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Summoned automaton lifecycle, persistent compartment and runtime tome distribution.

#pragma once

#include "EngineBound/AutomatonActivation.h"
#include "EngineBound/AutomatonStash.h"
#include "EngineBound/AutomatonSummonWatcher.h"

namespace SKSE
{
	class SerializationInterface;
}

namespace DwemerLogistics::Core::AutomatonModule
{
	// Call once, from the kDataLoaded SKSE message handler, after
	// LogisticsModule::OnDataLoaded. Resolves the 3 tiers' MGEF/BOOK
	// records, registers the summon watcher's and the activation watcher's
	// event sinks, resolves the stash CONT, and performs the one-shot
	// leveled-list tome injection.
	void OnDataLoaded();

	void OnGameSaved(SKSE::SerializationInterface* a_intfc);
	// the load is ONE loop in plugin.cpp that dispatches by record type;
	// the module only exposes begin / one-record / end.
	void OnLoadBegin();
	void OnLoadRecord(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length);
	void OnLoadEnd();
	std::uint32_t CoSaveRecordType();
	void OnRevert();

	// Exposed so Core::UIModule's Settings tab can show the last automaton
	// trigger result (diagnostic role,) and whether each
	// tier's.esl content resolved at all.
	EngineBound::AutomatonSummonWatcher& GetSummonWatcher();

	// Exposed so Core::UIModule can poll for a pending activation once per
	// frame and drive the compartment/organize actions.
	EngineBound::AutomatonActivation& GetActivation();
	EngineBound::AutomatonStash& GetStash();
}
