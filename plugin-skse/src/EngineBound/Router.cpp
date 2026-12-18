// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Forward direct deposits from registered routers after ContainerMenu closes.
// Guard reentrancy, preserve quest items, and use fallback only when no destination matches.

#include "Router.h"
#include "RuleEvaluation.h"

#include "CellProximity.h"
#include "ContainerInventory.h"
#include "ItemRefFactory.h"

#include "Engine/AmbiguityResolver.h"

#include "RE/C/ContainerMenu.h"
#include "RE/I/ItemRemoveReason.h"
#include "RE/M/MenuOpenCloseEvent.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESContainerChangedEvent.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include <algorithm>
#include <limits>
#include <unordered_map>

namespace DwemerLogistics::EngineBound
{
	void Router::Initialize(ContainerRegistry* a_registry)
	{
		m_registry = a_registry;
	}

	RE::BSEventNotifyControl Router::ProcessEvent(const RE::TESContainerChangedEvent* a_event,
		RE::BSTEventSource<RE::TESContainerChangedEvent>*)
	{
		if (!a_event || !m_registry || a_event->newContainer == 0) {
			return RE::BSEventNotifyControl::kContinue;
		}

		const auto routerFormID = a_event->newContainer;
		const auto config = m_registry->ConfigFor(routerFormID);
		if (!config || !config->isRouter) {
			return RE::BSEventNotifyControl::kContinue;
		}

		if (m_routingInProgress.contains(routerFormID)) {
			// Our own RemoveItem(..., moveToRef) call below fires another
			// TESContainerChangedEvent for this same router - 's
			// mandatory reentrancy guard stops that echo here.
			return RE::BSEventNotifyControl::kContinue;
		}

		if (m_containerMenuOpen) {
			m_pendingRoutes.push_back(PendingRoute{ routerFormID, a_event->baseObj, a_event->itemCount });
			spdlog::info("Router: deferred routing {} x formID {:#010x} into router {:#010x} - "
						 "ContainerMenu is open.",
				a_event->itemCount, a_event->baseObj, routerFormID);
			return RE::BSEventNotifyControl::kContinue;
		}

		RouteItem(routerFormID, a_event->baseObj, a_event->itemCount);
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl Router::ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
		RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
	{
		if (!a_event || !(a_event->menuName == RE::ContainerMenu::MENU_NAME)) {
			return RE::BSEventNotifyControl::kContinue;
		}

		m_containerMenuOpen = a_event->opening;
		if (!a_event->opening) {
			ProcessDeferredRouting();
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	void Router::ProcessDeferredRouting()
	{
		if (m_pendingRoutes.empty()) {
			return;
		}

		const auto pending = std::move(m_pendingRoutes);
		m_pendingRoutes.clear();

		spdlog::info("Router: ContainerMenu closed - processing {} deferred route(s).", pending.size());
		for (const auto& route : pending) {
			RouteItem(route.routerFormID, route.baseObjFormID, route.itemCount);
		}
	}

	void Router::RouteItem(std::uint32_t a_routerFormID, std::uint32_t a_baseObjFormID, std::int32_t a_itemCount)
	{
		if (!m_registry || a_itemCount <= 0) {
			return;
		}

		const auto [insertedIt, didInsert] = m_routingInProgress.insert(a_routerFormID);
		if (!didInsert) {
			return;  // already guarded by ProcessEvent, but defensive against direct callers
		}
		struct GuardRelease
		{
			std::unordered_set<std::uint32_t>* set;
			std::uint32_t id;
			~GuardRelease() { set->erase(id); }
		} guard{ &m_routingInProgress, a_routerFormID };

		auto* routerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_routerFormID);
		auto* boundObj = RE::TESForm::LookupByID<RE::TESBoundObject>(a_baseObjFormID);
		if (!routerRef || !boundObj) {
			spdlog::warn("Router: could not resolve router {:#010x} or item {:#010x} - routing skipped.",
				a_routerFormID, a_baseObjFormID);
			return;
		}

		// never move a quest item, no matter how
		// it ended up in the router - mirrors the same filter CraftExecutor
		// applies to the player's inventory.
		const auto safeCount = std::min<std::uint32_t>(static_cast<std::uint32_t>(a_itemCount),
			QueryNonQuestItemCount(routerRef, boundObj));
		if (safeCount == 0) {
			spdlog::info("Router: nothing eligible to forward for formID {:#010x} in router {:#010x} "
						 "(quest-protected, or already moved elsewhere).",
				a_baseObjFormID, a_routerFormID);
			return;
		}

		const auto item = ToItemRef(boundObj);
		auto* player = RE::PlayerCharacter::GetSingleton();

		std::vector<Engine::ContainerCandidate> candidates;
		std::unordered_map<std::uint32_t, RE::TESObjectREFR*> candidateRefs;

		const auto registeredContainers = m_registry->All();
		for (const auto& registered : registeredContainers) {
			if (registered.formID == a_routerFormID) {
				continue;  // a router forwards to OTHER containers, never to itself
			}

			auto* candidateRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(registered.formID);
			if (!candidateRef) {
				continue;
			}

			Engine::ContainerCandidate candidate;
			candidate.config = &registered.config;
			// CellProximity rejects unrelated interiors/worldspaces before comparing coordinates.
			const auto comparableDistance = player ? CellProximity::ComparableDistance(player, candidateRef) : std::nullopt;
			candidate.distance = comparableDistance.value_or((std::numeric_limits<float>::max)());
			candidate.currentQuantityOfItem = QueryContainerCount(candidateRef, boundObj);
			candidate.alreadyContainsItem = candidate.currentQuantityOfItem > 0;

			candidates.push_back(candidate);
			candidateRefs.emplace(registered.formID, candidateRef);
		}

		std::vector<const Engine::ContainerConfig*> ruleConfigs;
		for (const auto& candidate : candidates) ruleConfigs.push_back(candidate.config);
		const auto listMatcher = BuildFormListMatcher(ruleConfigs);
		const auto decision = Engine::AmbiguityResolver::Resolve(item, candidates, listMatcher);

		const auto routerEntry = std::find_if(registeredContainers.begin(), registeredContainers.end(),
			[&](const auto& c) { return c.formID == a_routerFormID; });
		const auto fallbackFormID = routerEntry != registeredContainers.end() ? routerEntry->config.routerFallbackFormID : 0;

		RE::TESObjectREFR* destination = nullptr;
		if (decision.hasWinner) {
			const auto refIt = candidateRefs.find(decision.winnerFormID);
			destination = refIt != candidateRefs.end() ? refIt->second : nullptr;
		} else if (fallbackFormID != 0) {
			const auto fallbackEntry = std::find_if(registeredContainers.begin(), registeredContainers.end(),
				[&](const auto& c) { return c.formID == fallbackFormID; });
			if (fallbackEntry == registeredContainers.end() || !Engine::AcceptsRouterFallback(fallbackEntry->config, item, listMatcher)) {
				spdlog::info("Router: fallback {:#010x} unavailable or excluded item {:#010x}; item stays in router", fallbackFormID, a_baseObjFormID);
				return;
			}
			destination = RE::TESForm::LookupByID<RE::TESObjectREFR>(fallbackFormID);
			if (!destination) {
				spdlog::warn("Router: configured fallback {:#010x} for router {:#010x} could not be resolved - "
							 "item stays in the router.",
					fallbackFormID, a_routerFormID);
			}
		}

		if (!destination) {
			spdlog::info("Router: {} x formID {:#010x} has no destination ({}) - stays in router {:#010x}.",
				safeCount, a_baseObjFormID, decision.reason, a_routerFormID);
			return;
		}

		// RemoveItem with a moveToRef is the
		// engine's own atomic remove-then-add between two containers -
		// confirmed by the signature in TESObjectREFR.h - rather than a
		// separate RemoveItem+AddObjectToContainer pair this code would have
		// to sequence itself.
		routerRef->RemoveItem(boundObj, static_cast<std::int32_t>(safeCount), RE::ITEM_REMOVE_REASON::kRemove,
			nullptr, destination);

		spdlog::info("Router: moved {} x formID {:#010x} from router {:#010x} to {:#010x} ({}).",
			safeCount, a_baseObjFormID, a_routerFormID, destination->GetFormID(), decision.reason);
	}
}
