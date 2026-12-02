// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Forward direct deposits from registered routers after ContainerMenu closes.
// Guard reentrancy, preserve quest items, and use fallback only when no destination matches.

#pragma once

#include "ContainerRegistry.h"

#include "RE/B/BSTEvent.h"

#include <cstdint>
#include <unordered_set>
#include <vector>

namespace RE
{
	struct TESContainerChangedEvent;
	class MenuOpenCloseEvent;
}

namespace DwemerLogistics::EngineBound
{
	class Router :
		public RE::BSTEventSink<RE::TESContainerChangedEvent>,
		public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		// Must be called once before the sinks are registered with
		// RE::ScriptEventSourceHolder / RE::UI (Core::LogisticsModule).
		void Initialize(ContainerRegistry* a_registry);

		RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event,
			RE::BSTEventSource<RE::TESContainerChangedEvent>* a_eventSource) override;

		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
			RE::BSTEventSource<RE::MenuOpenCloseEvent>* a_eventSource) override;

	private:
		struct PendingRoute
		{
			std::uint32_t routerFormID = 0;
			std::uint32_t baseObjFormID = 0;
			std::int32_t itemCount = 0;
		};

		// Resolves the winning destination for a_baseObjFormID currently
		// sitting in the router a_routerFormID and moves it there natively
		// (RE::TESObjectREFR::RemoveItem with a moveToRef, which the engine
		// itself performs as a single remove+add). Safe to call re-entrantly
		// for a DIFFERENT router; guards against re-entering for the SAME
		// one via m_routingInProgress.
		void RouteItem(std::uint32_t a_routerFormID, std::uint32_t a_baseObjFormID, std::int32_t a_itemCount);

		void ProcessDeferredRouting();

		ContainerRegistry* m_registry = nullptr;
		std::unordered_set<std::uint32_t> m_routingInProgress;
		std::vector<PendingRoute> m_pendingRoutes;
		bool m_containerMenuOpen = false;
	};
}
