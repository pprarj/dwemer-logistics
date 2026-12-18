// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Proximity and Tier 3 global deposits through the shared destination resolver.
// Snapshot inventory before mutation and report per-item exclusion or transfer reasons.

#include "DepositAction.h"

#include "CellProximity.h"
#include "ContainerInventory.h"
#include "ContainerRegistry.h"
#include "ItemRefFactory.h"
#include "RuleEvaluation.h"

#include "Engine/AmbiguityResolver.h"

#include "RE/B/BGSDefaultObjectManager.h"
#include "RE/I/ItemRemoveReason.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SendHUDMessage.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include <format>
#include <limits>
#include <unordered_map>
#include <vector>

namespace DwemerLogistics::EngineBound::DepositAction
{
	namespace
	{
		// Cap expanded diagnostics in the UI; the result message reports only actual moves.
		void LogNotMovedDetail(const char* a_context, const std::vector<std::string>& a_notMovedDetail)
		{
			for (const auto& line : a_notMovedDetail) {
				spdlog::info("DepositAction ({}): not moved - {}.", a_context, line);
			}
		}

		// (E1): the gold base object through the manager's own accessor,
		// which applies the runtime-dependent MapIndex (the raw `objects[]`
		// array does not - harmless for kGold = 3, a trap for any index past
		// 188). GetObject is a <wingdi.h> macro (GetObjectA/W) in this
		// translation unit, so it is undefined for the one call that needs
		// the real name. Null is a valid, handled case (manager not ready).
		RE::TESBoundObject* ResolveGoldObject()
		{
			auto* defaultObjects = RE::BGSDefaultObjectManager::GetSingleton();
			if (!defaultObjects || !defaultObjects->IsObjectInitialized(RE::DEFAULT_OBJECT::kGold)) {
				return nullptr;
			}
#ifdef GetObject
#	undef GetObject
#endif
			auto* goldForm = defaultObjects->GetObject(RE::DEFAULT_OBJECT::kGold);
			return goldForm ? goldForm->As<RE::TESBoundObject>() : nullptr;
		}
	}

	std::string RunProximityDeposit(
		ContainerRegistry& a_registry, float a_radius, bool a_includeGold, std::uint32_t a_maxItemsTotal)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return "no player reference - deposit skipped.";
		}

		RE::TESBoundObject* goldObject = ResolveGoldObject();

		// Built once, up front - distance to the player does not change
		// while resolving this single deposit action, and re-resolving the
		// same formIDs per item would be wasted work.
		struct CandidateContainer
		{
			RE::TESObjectREFR* ref = nullptr;
			const Engine::ContainerConfig* config = nullptr;
			float distance = 0.0f;
		};
		std::vector<CandidateContainer> containersInRange;
		const auto registeredContainers = a_registry.All();
		for (const auto& registered : registeredContainers) {
			auto* containerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(registered.formID);
			if (!containerRef) {
				continue;
			}
			// Reject distances across unrelated cells/worldspaces; raw coordinates are not comparable.
			const auto distance = CellProximity::ComparableDistance(player, containerRef);
			if (!distance || *distance > a_radius) {
				continue;
			}
			containersInRange.push_back(CandidateContainer{ containerRef, &registered.config, *distance });
		}

		if (containersInRange.empty()) {
			return "no registered container within the deposit radius - nothing to do.";
		}

		std::vector<const Engine::ContainerConfig*> ruleConfigs;
		for (const auto& c : containersInRange) ruleConfigs.push_back(c.config);
		const auto listMatcher = BuildFormListMatcher(ruleConfigs);
		std::uint32_t remainingBudget = a_maxItemsTotal;
		std::size_t itemTypesMoved = 0;
		std::size_t itemTypesSkippedBudget = 0;
		std::size_t itemTypesSkippedNoDestination = 0;

		// Keep the latest operation result available in the panel as well as the log.
		std::vector<std::string> notMovedDetail;

		// Collected first, then moved in a second pass - RemoveItem below
		// mutates the player's inventory, and iterating a live inventory
		// while mutating it is not safe to assume (item
		// 1 already relies on the engine's own atomic RemoveItem for a single
		// stack; this project does not assume anything stronger about
		// re-entrant iteration).
		struct PendingMove
		{
			RE::TESBoundObject* object = nullptr;
			std::uint32_t count = 0;
			RE::TESObjectREFR* destination = nullptr;
			std::string reason;
		};
		std::vector<PendingMove> moves;

		EnumerateDepositEligibleContents(player, goldObject, a_includeGold,
			[&](RE::TESBoundObject* a_object, std::uint32_t a_count) {
				const auto item = ToItemRef(a_object);
				const auto itemLabel = !item.editorID.empty() ? item.editorID
																: std::format("formID {:#010x}", a_object->GetFormID());

				if (remainingBudget == 0) {
					++itemTypesSkippedBudget;
					notMovedDetail.push_back(std::format("{} x{} (budget exhausted)", itemLabel, a_count));
					return;
				}

				std::vector<Engine::ContainerCandidate> candidates;
				candidates.reserve(containersInRange.size());
				for (const auto& candidateContainer : containersInRange) {
					Engine::ContainerCandidate candidate;
					candidate.config = candidateContainer.config;
					candidate.distance = candidateContainer.distance;
					candidate.currentQuantityOfItem = QueryContainerCount(candidateContainer.ref, a_object);
					candidate.alreadyContainsItem = candidate.currentQuantityOfItem > 0;
					candidates.push_back(candidate);
				}

				const auto decision = Engine::AmbiguityResolver::Resolve(item, candidates, listMatcher);
				if (!decision.hasWinner) {
					++itemTypesSkippedNoDestination;
					notMovedDetail.push_back(std::format("{} x{} (no destination: {})", itemLabel, a_count, decision.reason));
					return;
				}

				RE::TESObjectREFR* destination = nullptr;
				for (const auto& candidateContainer : containersInRange) {
					if (candidateContainer.config->containerFormID == decision.winnerFormID) {
						destination = candidateContainer.ref;
						break;
					}
				}
				if (!destination) {
					++itemTypesSkippedNoDestination;
					notMovedDetail.push_back(
						std::format("{} x{} (winner formID {:#010x} not in range list)", itemLabel, a_count, decision.winnerFormID));
					return;
				}

				// Not std::min: <wingdi.h>, pulled in transitively by
				// RE/B/BGSDefaultObjectManager.h in this translation unit,
				// redefines min/max as macros (same issue Core/UIModule.cpp
				// already documents for the same reason).
				const auto moveCount = a_count < remainingBudget ? a_count : remainingBudget;
				remainingBudget -= moveCount;
				++itemTypesMoved;
				moves.push_back(PendingMove{ a_object, moveCount, destination, decision.reason });
			});

		for (const auto& move : moves) {
			// - log before the destructive move,
			// same rule and same atomic RemoveItem(..., moveToRef) pattern
			// Router.cpp already uses for router forwarding.
			spdlog::info("DepositAction: moving {} x formID {:#010x} from player to container {:#010x} ({}).",
				move.count, move.object->GetFormID(), move.destination->GetFormID(), move.reason);
			player->RemoveItem(
				move.object, static_cast<std::int32_t>(move.count), RE::ITEM_REMOVE_REASON::kRemove, nullptr, move.destination);
			// Player feedback: the whole operation used to be silent unless
			// the player opened Settings to read "Last deposit". Reuses the
			// SAME HUD message + pickup/drop sound the vanilla game shows
			// when you drop an item (RE::SendHUDMessage::
			// ShowInventoryChangeMessage, confirmed real in
			// SendHUDMessage.h/.cpp - it resolves the item's own localized
			// name and the vanilla "removed from inventory" phrase itself,
			// nothing invented here), so this reads exactly like a normal
			// game message rather than a custom one.
			RE::SendHUDMessage::ShowInventoryChangeMessage(
				move.object, static_cast<std::int32_t>(move.count), /*a_added=*/false, /*a_playSound=*/true);
		}

		// (player feedback): the RESULT message reports only what
		// actually happened - what got deposited, never a tally or list of
		// what did not. Full per-item detail (why each skipped type was
		// skipped) still goes to the log for troubleshooting.
		LogNotMovedDetail("proximity", notMovedDetail);

		if (moves.empty()) {
			if (itemTypesSkippedNoDestination > 0) {
				return "nothing moved - no matching destination among the container(s) in range (see the log for detail).";
			}
			return "nothing eligible to deposit (quest/equipped/favorited/hotkeyed items and gold are never moved).";
		}

		return std::format("moved {} item type(s) into {} container(s) in range.", itemTypesMoved, containersInRange.size());
	}

	bool AnyContainerInRange(ContainerRegistry& a_registry, float a_radius)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return false;
		}
		const auto registeredContainers = a_registry.All();
		for (const auto& registered : registeredContainers) {
			auto* containerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(registered.formID);
			if (!containerRef) {
				continue;
			}
			const auto distance = CellProximity::ComparableDistance(player, containerRef);
			if (distance && *distance <= a_radius) {
				return true;
			}
		}
		return false;
	}

	std::string RunGlobalDeposit(ContainerRegistry& a_registry, bool a_includeGold, std::uint32_t a_maxItemsTotal)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return "no player reference - deposit skipped.";
		}

		RE::TESBoundObject* goldObject = ResolveGoldObject();

		// no radius cutoff at all - every
		// container the player has explicitly tagged globallyAvailable is a
		// candidate, regardless of distance/cell. CellProximity::
		// ComparableDistance still feeds the tie-break (treated as worst-
		// case when not comparable), same as Router.cpp already does.
		struct CandidateContainer
		{
			RE::TESObjectREFR* ref = nullptr;
			const Engine::ContainerConfig* config = nullptr;
			float distance = 0.0f;
		};
		std::vector<CandidateContainer> globalContainers;
		const auto registeredContainers = a_registry.All();
		std::size_t diagnosticCandidates = 0;
		for (const auto& registered : registeredContainers) {
			if (!registered.config.globallyAvailable) {
				continue;
			}
			if (diagnosticCandidates++ < 32) spdlog::info("DepositAction (global): candidate {:#010x} name='{}' global={} mode={} allow={} exclude={}",
				registered.formID, registered.config.displayName, registered.config.globallyAvailable, static_cast<int>(registered.config.mode), registered.config.rules.size(), registered.config.blacklist.size());
			auto* containerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(registered.formID);
			if (!containerRef) {
				continue;
			}
			const auto comparableDistance = CellProximity::ComparableDistance(player, containerRef);
			// (std::numeric_limits<float>::max) - extra parens defeat a
			// <windows.h> `max` macro pulled in transitively by
			// RE/B/BGSDefaultObjectManager.h in this translation unit (same
			// collision class Core/UIModule.cpp already documents).
			globalContainers.push_back(
				CandidateContainer{ containerRef, &registered.config, comparableDistance.value_or((std::numeric_limits<float>::max)()) });
		}

		if (globalContainers.empty()) {
			return "no container tagged \"available globally\" - nothing to do.";
		}

		std::vector<const Engine::ContainerConfig*> ruleConfigs;
		for (const auto& c : globalContainers) ruleConfigs.push_back(c.config);
		const auto listMatcher = BuildFormListMatcher(ruleConfigs);
		std::uint32_t remainingBudget = a_maxItemsTotal;
		std::size_t itemTypesMoved = 0;
		std::size_t itemTypesSkippedBudget = 0;
		std::size_t itemTypesSkippedNoDestination = 0;

		// Report per-item reasons to distinguish exclusions, unmatched destinations and transfer failure.
		std::vector<std::string> notMovedDetail;

		struct PendingMove
		{
			RE::TESBoundObject* object = nullptr;
			std::uint32_t count = 0;
			RE::TESObjectREFR* destination = nullptr;
			std::string reason;
		};
		std::vector<PendingMove> moves;

		EnumerateDepositEligibleContents(player, goldObject, a_includeGold,
			[&](RE::TESBoundObject* a_object, std::uint32_t a_count) {
				const auto item = ToItemRef(a_object);
				const auto itemLabel = !item.editorID.empty() ? item.editorID
																: std::format("formID {:#010x}", a_object->GetFormID());

				if (remainingBudget == 0) {
					++itemTypesSkippedBudget;
					notMovedDetail.push_back(std::format("{} x{} (budget exhausted)", itemLabel, a_count));
					return;
				}

				std::vector<Engine::ContainerCandidate> candidates;
				candidates.reserve(globalContainers.size());
				for (const auto& candidateContainer : globalContainers) {
					Engine::ContainerCandidate candidate;
					candidate.config = candidateContainer.config;
					candidate.distance = candidateContainer.distance;
					candidate.currentQuantityOfItem = QueryContainerCount(candidateContainer.ref, a_object);
					candidate.alreadyContainsItem = candidate.currentQuantityOfItem > 0;
					candidates.push_back(candidate);
				}

				const auto decision = Engine::AmbiguityResolver::Resolve(item, candidates, listMatcher);
				if (!decision.hasWinner) {
					++itemTypesSkippedNoDestination;
					notMovedDetail.push_back(std::format("{} x{} type={} (no destination: {})", itemLabel, a_count, item.formType, decision.reason));
					return;
				}

				RE::TESObjectREFR* destination = nullptr;
				for (const auto& candidateContainer : globalContainers) {
					if (candidateContainer.config->containerFormID == decision.winnerFormID) {
						destination = candidateContainer.ref;
						break;
					}
				}
				if (!destination) {
					++itemTypesSkippedNoDestination;
					notMovedDetail.push_back(
						std::format("{} x{} (winner formID {:#010x} not resolvable)", itemLabel, a_count, decision.winnerFormID));
					return;
				}

				const auto moveCount = a_count < remainingBudget ? a_count : remainingBudget;
				remainingBudget -= moveCount;
				++itemTypesMoved;
				moves.push_back(PendingMove{ a_object, moveCount, destination, decision.reason });
			});

		for (const auto& move : moves) {
			spdlog::info("DepositAction (global): moving {} x formID {:#010x} from player to container {:#010x} ({}).",
				move.count, move.object->GetFormID(), move.destination->GetFormID(), move.reason);
			player->RemoveItem(
				move.object, static_cast<std::int32_t>(move.count), RE::ITEM_REMOVE_REASON::kRemove, nullptr, move.destination);
			RE::SendHUDMessage::ShowInventoryChangeMessage(
				move.object, static_cast<std::int32_t>(move.count), /*a_added=*/false, /*a_playSound=*/true);
		}

		LogNotMovedDetail("global", notMovedDetail);

		if (moves.empty()) {
			if (itemTypesSkippedNoDestination > 0) {
				return "nothing moved - no matching destination among the globally-available container(s) (see the log for detail).";
			}
			return "nothing eligible to distribute (quest/equipped/favorited/hotkeyed items and gold are never moved).";
		}

		return std::format(
			"distributed {} item type(s) across {} globally-available container(s).", itemTypesMoved, globalContainers.size());
	}
}
