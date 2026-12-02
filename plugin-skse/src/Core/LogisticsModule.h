// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Container registry, router and zero-transfer virtual inventory lifecycle wiring.
// Co-save records are dispatched from the single cursor in plugin.cpp.

#pragma once

#include "EngineBound/AlchemyCraftExecutor.h"
#include "EngineBound/AlchemyStationKeyword.h"
#include "EngineBound/ContainerEligibility.h"
#include "EngineBound/ContainerRegistry.h"
#include "EngineBound/Router.h"
#include "Engine/VirtualInventory.h"

namespace SKSE
{
	class SerializationInterface;
}

namespace DwemerLogistics::Core::LogisticsModule
{
	// Call once, from the kDataLoaded SKSE message handler. Also registers
	// Router's event sinks with RE::ScriptEventSourceHolder / RE::UI.
	void OnDataLoaded();

	EngineBound::ContainerRegistry& GetContainerRegistry();
	EngineBound::Router& GetRouter();
	EngineBound::ContainerEligibility& GetContainerEligibility();
	Engine::VirtualInventory& GetVirtualInventory();
	EngineBound::AlchemyCraftExecutor& GetAlchemyCraftExecutor();
	EngineBound::AlchemyStationKeyword& GetAlchemyStationKeyword();

	// Rebuilds GetVirtualInventory from the player + every registered
	// container within a_radius. See for what
	// this does not yet do (merchant/ownership exclusion, event-driven
	// cache invalidation).
	void RebuildVirtualInventory(float a_radius);

	// a cheap probe, safe to call every
	// frame a station tab renders - GetContainerRegistry.UnresolvedCount
	// short-circuits it to a single size_t comparison (no engine call at
	// all) whenever there is nothing pending, so it does not need to be
	// gated behind any "already refreshed once" flag the way the full
	// RebuildVirtualInventory above is (performance budget).
	// Deliberately separate from RebuildVirtualInventory: Core::UIModule's
	// g_virtualInventoryEverRefreshed only fires the auto-refresh ONCE per
	// process, at whichever station (Crafting OR Alchemy - they share the
	// flag) the player happens to reach first after a cold boot, which may
	// not be anywhere near the specific container that still needs
	// relocating. That permanently spends the one
	// automatic attempt before the player ever gets close enough for it to
	// find anything, and only a manual "Refresh" click (or another process
	// restart) could ever retry it. Calling this separately, unconditionally,
	// every frame lets the retry actually happen the moment the player is
	// close enough, without waiting on that one-shot flag. Returns true if
	// it relocated at least one previously-unresolved container this call -
	// the caller should follow up with a full RebuildVirtualInventory in
	// that case, since this only fixes registration, not the virtual
	// inventory contents of the newly-found container.
	bool TryRelocatePendingContainers(float a_radius);

	// SKSE serialization lifecycle - called
	// from the free-function callbacks plugin.cpp registers with
	// SKSE::GetSerializationInterface.
	void OnGameSaved(const SKSE::SerializationInterface* a_intfc);
	// the load is ONE loop in plugin.cpp that dispatches by record type.
	void OnLoadBegin();
	void OnLoadRecord(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length);
	void OnLoadEnd();
	std::uint32_t CoSaveRecordType();
	void OnRevert();

	// ( candidate fix): finishes the
	// container restore OnGameLoaded only buffered - called from
	// plugin.cpp's kPostLoadGame handler (SKSE::MessagingInterface), a
	// separate message from kDataLoaded/OnMessage.
	void OnPostLoadGame();
}
