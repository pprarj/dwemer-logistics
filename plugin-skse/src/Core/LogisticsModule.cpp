// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Container registry, router and zero-transfer virtual inventory lifecycle wiring.
// Co-save records are dispatched from the single cursor in plugin.cpp.

#include "LogisticsModule.h"
#include "EngineBound/ContainerPresets.h"

#include "AppConfig.h"
#include "EngineBound/VirtualInventorySync.h"

#include "RE/M/MenuOpenCloseEvent.h"
#include "RE/S/ScriptEventSourceHolder.h"
#include "RE/T/TESContainerChangedEvent.h"
#include "RE/U/UI.h"

namespace DwemerLogistics::Core::LogisticsModule
{
	namespace
	{
		EngineBound::ContainerRegistry g_containerRegistry;
		EngineBound::Router g_router;
		EngineBound::ContainerEligibility g_containerEligibility;
		Engine::VirtualInventory g_virtualInventory;
		EngineBound::AlchemyCraftExecutor g_alchemyCraftExecutor;
		EngineBound::AlchemyStationKeyword g_alchemyStationKeyword;
	}

	void OnDataLoaded()
	{
		EngineBound::ContainerPresets::Initialize(&g_containerRegistry);
		g_router.Initialize(&g_containerRegistry);
		// the alchemy queue reuses the same
		// crafting_queue.seconds_per_unit interval Module A's CraftExecutor
		// already reads (no separate alchemy-only config knob yet).
		g_alchemyCraftExecutor.Initialize(AppConfig::Get().craftingQueue.secondsPerUnit);
		g_alchemyStationKeyword.Initialize();

		// scans every loaded TESFaction
		// for its vendor chest / prison-system container, same timing
		// requirement as RecipeCatalog::Build (needs TESDataHandler's forms
		// already loaded, which kDataLoaded guarantees).
		g_containerEligibility.Build();

		// ScriptEventSourceHolder needs the explicit
		// template argument to disambiguate which of its many
		// BSTEventSource<T> bases to add the sink to; RE::UI exposes the
		// same templated AddEventSink for MenuOpenCloseEvent.
		RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESContainerChangedEvent>(&g_router);
		RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(&g_router);
		// Log-only sink : records a menu change while an
		// alchemy order is pending.
		RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(&g_alchemyCraftExecutor);

		spdlog::info("LogisticsModule: Module B/C EngineBound ready (0 container(s) registered yet - "
					 "kDataLoaded fires before any save is loaded; registration/config hotkey/UI is "
					 "available after initialization). Router event sinks installed, co-save "
					 "persistence wired, and virtual inventory eligibility filter built"
					 ".");
	}

	EngineBound::ContainerRegistry& GetContainerRegistry() { return g_containerRegistry; }
	EngineBound::Router& GetRouter() { return g_router; }
	EngineBound::ContainerEligibility& GetContainerEligibility() { return g_containerEligibility; }
	Engine::VirtualInventory& GetVirtualInventory() { return g_virtualInventory; }
	EngineBound::AlchemyCraftExecutor& GetAlchemyCraftExecutor() { return g_alchemyCraftExecutor; }
	EngineBound::AlchemyStationKeyword& GetAlchemyStationKeyword() { return g_alchemyStationKeyword; }

	void RebuildVirtualInventory(float a_radius)
	{
		// give any container the co-save
		// restore could not resolve at load time one more chance, right
		// here - this runs every time the player hits Refresh (or the
		// automatic first-visit refresh, Core/UIModule.cpp), which is
		// exactly when they are near their crafting/alchemy setup already.
		g_containerRegistry.TryRelocateUnresolved(a_radius);
		g_alchemyCraftExecutor.AuditRetained("before virtual inventory rebuild");  // marker M4
		EngineBound::VirtualInventorySync::Rebuild(g_virtualInventory, g_containerRegistry, g_containerEligibility, a_radius);
	}

	bool TryRelocatePendingContainers(float a_radius)
	{
		// UnresolvedCount == 0 is a plain size_t compare on the registry's
		// own member - no ForEachReferenceInRange call happens unless there
		// is actually something pending, so this stays cheap on every frame
		// once the registry is caught up.
		if (g_containerRegistry.UnresolvedCount() == 0) {
			return false;
		}
		return g_containerRegistry.TryRelocateUnresolved(a_radius) > 0;
	}

	void OnGameSaved(const SKSE::SerializationInterface* a_intfc)
	{
		g_containerRegistry.SaveToCoSave(a_intfc);
	}

	void OnLoadBegin() { g_containerRegistry.BeginCoSaveLoad(); }
	void OnLoadRecord(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length)
	{
		g_containerRegistry.ReadCoSaveRecord(a_intfc, a_version, a_length);
	}
	void OnLoadEnd() { g_containerRegistry.EndCoSaveLoad(); EngineBound::ContainerPresets::AfterRestore(); }
	std::uint32_t CoSaveRecordType() { return EngineBound::ContainerRegistry::CoSaveRecordType(); }

	void OnRevert()
	{
		EngineBound::ContainerPresets::Revert();
		g_containerRegistry.Clear();
		g_alchemyCraftExecutor.AbandonRetained();  //
		// drop the cached virtual
		// inventory too, defense in depth alongside Core::UIModule::
		// OnRevert resetting the "already refreshed" flag - between this
		// call and the next tab render that repopulates it for real, there
		// should be no window where a stale, pre-reload snapshot is still
		// readable through GetVirtualInventory.
		g_virtualInventory.Clear();
	}

	void OnPostLoadGame()
	{
		// ContainerRegistry::LoadFromCoSave
		// now calls ResolvePendingRestore itself, synchronously, so by the
		// time kPostLoadGame fires this is normally a no-op (m_pendingRestore
		// already empty) - kept as defense in depth, not the sole trigger
		// anymore (see ContainerRegistry.h for why relying on it alone was
		// the leading suspect for).
		g_containerRegistry.ResolvePendingRestore();
		EngineBound::ContainerPresets::AfterRestore();
	}
}
