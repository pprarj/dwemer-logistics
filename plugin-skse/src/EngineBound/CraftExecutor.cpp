// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Game-thread recipe execution from the zero-transfer virtual inventory.
// Consume player inventory first, then eligible containers by distance; grant engine recipe XP.

#include "CraftExecutor.h"

#include "Engine/VirtualInventory.h"
#include "VanillaStat.h"

#include <optional>

#include "RE/B/BGSConstructibleObject.h"
#include "RE/I/ItemRemoveReason.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

namespace DwemerLogistics::EngineBound
{
	namespace
	{
		// pure logic identity resolution: the Recipe/ItemRef values in play here
		// were all produced by ItemRefFactory::ToItemRef from a form that was
		// loaded in THIS session, so formID is always the resolved runtime
		// value (- formID wins when present). EditorID
		// fallback is not needed on this path.
		RE::TESBoundObject* ResolveBoundObject(const Engine::ItemRef& a_item)
		{
			if (a_item.formID == 0) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESBoundObject>(a_item.formID);
		}

		// Same pattern AlchemyCraftExecutor::ResolveSource already uses for
		// its own VirtualInventory::PlanConsumption steps.
		RE::TESObjectREFR* ResolveSource(const Engine::InventorySource& a_source, RE::PlayerCharacter* a_player)
		{
			if (a_source.isPlayer) {
				return a_player;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_source.sourceFormID);
		}
	}

	void CraftExecutor::Initialize(SkillMapping* a_skillMapping, double a_secondsPerUnit)
	{
		m_skillMapping = a_skillMapping;
		m_queue = Engine::CraftQueue(a_secondsPerUnit);
	}

	std::size_t CraftExecutor::Enqueue(Engine::Recipe a_recipe, std::uint32_t a_quantity, RE::BGSKeyword* a_benchKeywordForm)
	{
		const std::size_t orderId = m_queue.Enqueue(std::move(a_recipe), a_quantity);
		m_orderBenchKeyword[orderId] = a_benchKeywordForm;
		return orderId;
	}

	bool CraftExecutor::Cancel(std::size_t a_orderId)
	{
		m_orderBenchKeyword.erase(a_orderId);
		return m_queue.Cancel(a_orderId);
	}

	void CraftExecutor::Pause() { m_queue.Pause(); }
	void CraftExecutor::Resume() { m_queue.Resume(); }

	void CraftExecutor::Tick(double a_deltaSeconds, Engine::VirtualInventory& a_virtualInventory)
	{
		if (m_queue.IsEmpty()) {
			return;
		}

		const std::size_t frontOrderId = m_queue.Orders().front().id;
		RE::BGSKeyword* benchKeywordForm = nullptr;
		if (const auto it = m_orderBenchKeyword.find(frontOrderId); it != m_orderBenchKeyword.end()) {
			benchKeywordForm = it->second;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		SkillMapping* skillMapping = m_skillMapping;

		auto availability = [&a_virtualInventory](const Engine::ItemRef& a_item) {
			return a_virtualInventory.Available(a_item);
		};

		// Plans consumption (player first, then containers by ascending
		// distance -) immediately before removing
		// anything for real, same ordering AlchemyCraftExecutor::Craft
		// already relies on for its own PlanConsumption calls. CraftQueue::
		// Tick only calls this once availability(item) >= count has already
		// been confirmed for the same unit (see CraftQueue.cpp HasMaterials),
		// so a nullopt plan here would mean the inventory changed out from
		// under us mid-tick - logged, never a crash.
		auto consume = [&a_virtualInventory, player](const Engine::ItemRef& a_item, std::uint32_t a_count) {
			auto* obj = ResolveBoundObject(a_item);
			if (!obj) {
				spdlog::error("CraftExecutor: could not resolve ingredient '{}' (formID {:#010x}) to remove it.",
					a_item.editorID, a_item.formID);
				return;
			}

			const auto plan = a_virtualInventory.PlanConsumption(a_item, a_count);
			if (!plan) {
				spdlog::error("CraftExecutor: availability for '{}' changed mid-tick - unit produced short an "
							 "ingredient.",
					a_item.editorID);
				return;
			}

			for (const auto& step : *plan) {
				auto* sourceRef = ResolveSource(step.source, player);
				if (!sourceRef) {
					spdlog::error("CraftExecutor: could not resolve consumption source for '{}'.", a_item.editorID);
					continue;
				}
				sourceRef->RemoveItem(obj, static_cast<std::int32_t>(step.count), RE::ITEM_REMOVE_REASON::kRemove,
					nullptr, nullptr);
			}
			a_virtualInventory.ApplyConsumption(a_item, *plan);
			spdlog::info("CraftExecutor: consumed {} x '{}' (player-first, then containers).",
				a_count, a_item.editorID);
		};

		auto produce = [player, skillMapping, benchKeywordForm](const Engine::Recipe& a_recipe, std::uint32_t a_unitCount) {
			if (!player) {
				spdlog::error("CraftExecutor: no PlayerCharacter singleton, cannot grant crafted item.");
				return;
			}

			auto* resultObj = ResolveBoundObject(a_recipe.resultItem);
			if (!resultObj) {
				spdlog::error("CraftExecutor: could not resolve result item '{}' (formID {:#010x}).",
					a_recipe.resultItem.editorID, a_recipe.resultItem.formID);
				return;
			}

			player->AddObjectToContainer(resultObj, nullptr, static_cast<std::int32_t>(a_unitCount), nullptr);
			spdlog::info("CraftExecutor: produced {} x '{}' for the player.", a_unitCount, a_recipe.resultItem.editorID);

			if (!skillMapping || !benchKeywordForm) {
				return;
			}
			const auto skill = skillMapping->SkillForBenchKeyword(benchKeywordForm);
			if (!skill) {
				return;  // unrecognized/no-XP station (e.g. cooking pot, tanning rack)
			}

			auto* cobj = RE::TESForm::LookupByID<RE::BGSConstructibleObject>(a_recipe.sourceFormID);
			if (!cobj) {
				spdlog::error("CraftExecutor: could not re-resolve source COBJ (formID {:#010x}) to grant XP.",
					a_recipe.sourceFormID);
				return;
			}

			const float skillUse = cobj->CalcSkillUse();
			player->AddSkillExperience(*skill, skillUse);
			spdlog::info("CraftExecutor: granted {:.2f} skill use ({}) for crafting '{}'.",
				skillUse, static_cast<int>(*skill), a_recipe.resultItem.editorID);

			// the forge counts "Weapons Made"/"Armor Made" through the engine's ItemCrafted
			// handler, one event per unit; other stations (cooking, smelting, tanning) are left
			// alone - no stat was measured for them.
			if (*skill == RE::ActorValue::kSmithing) {
				const auto kind = resultObj->IsWeapon() ? std::optional<CraftedKind>(CraftedKind::kWeaponSmithing)
				                  : resultObj->IsArmor() ? std::optional<CraftedKind>(CraftedKind::kArmorSmithing)
				                                         : std::nullopt;
				if (kind) {
					for (std::uint32_t i = 0; i < a_unitCount; ++i) {
						SendItemCraftedEvent(resultObj, *kind);
					}
				}
			}
		};

		const auto outcome = m_queue.Tick(a_deltaSeconds, availability, consume, produce);

		if (outcome.orderCompleted) {
			m_orderBenchKeyword.erase(frontOrderId);
		}
	}
}
