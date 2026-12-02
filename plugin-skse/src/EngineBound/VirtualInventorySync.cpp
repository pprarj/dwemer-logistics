// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Rebuild a pure inventory view from eligible live sources.
// Verify dynamically created potion/poison forms remain in the manager tables before reading.

#include "VirtualInventorySync.h"

#include "CellProximity.h"
#include "ContainerInventory.h"
#include "ItemRefFactory.h"

#include "RE/B/BGSCreatedObjectManager.h"
#include "RE/M/MagicItem.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

namespace DwemerLogistics::EngineBound
{
	namespace
	{
		// a created potion/poison the player holds must still be in the
		// manager's table with this very pointer; otherwise it was torn down while
		// in the inventory and touching it again is unsafe.
		bool IsCreatedItemLive(RE::TESBoundObject* a_object)
		{
			if (!a_object || !a_object->IsDynamicForm() || !a_object->Is(RE::FormType::AlchemyItem)) {
				return true;
			}
			auto* manager = RE::BGSCreatedObjectManager::GetSingleton();
			if (!manager) {
				return true;
			}
			const auto formID = a_object->GetFormID();
			for (auto* table : { &manager->potions, &manager->poisons }) {
				const auto it = table->find(formID);
				if (it != table->end() && it->second.magicItem == reinterpret_cast<RE::MagicItem*>(a_object)) {
					return true;
				}
			}
			spdlog::warn("VirtualInventorySync: dangling created item {:#010x} ({:#x}) is not in the created-object "
						 "tables - skipped.",
				formID, reinterpret_cast<std::uintptr_t>(a_object));
			return false;
		}
	}

	void VirtualInventorySync::Rebuild(Engine::VirtualInventory& a_inventory, const ContainerRegistry& a_registry,
		const ContainerEligibility& a_eligibility, float a_radius)
	{
		a_inventory.Clear();

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			spdlog::error("VirtualInventorySync::Rebuild: no PlayerCharacter singleton available.");
			return;
		}

		// player inventory is always part of the virtual
		// inventory, distance 0 (drives the consumption-order guarantee in
		// Engine::VirtualInventory::PlanConsumption).
		EnumerateNonQuestContainerContents(player, [&a_inventory](RE::TESBoundObject* a_object, std::uint32_t a_count) {
			if (!IsCreatedItemLive(a_object)) {
				return;
			}
			Engine::InventorySource source;
			source.isPlayer = true;
			source.distance = 0.0f;
			a_inventory.SetStock(ToItemRef(a_object), source, a_count);
		});

		std::size_t containersInRange = 0;
		std::size_t containersExcluded = 0;

		for (const auto& registered : a_registry.All()) {
			auto* containerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(registered.formID);
			if (!containerRef) {
				spdlog::warn("VirtualInventorySync: registered container {:#010x} could not be resolved this "
							 "rebuild (cell unloaded and reference not actually persistent?) - skipped.",
					registered.formID);
				continue;
			}

			// CellProximity rejects unrelated interiors/worldspaces before comparing coordinates.
			const auto comparableDistance = CellProximity::ComparableDistance(player, containerRef);
			if (!comparableDistance || *comparableDistance > a_radius) {
				continue;
			}
			const float distance = *comparableDistance;

			// merchant chests, prison-
			// system containers, corpses, and containers owned by someone
			// other than the player never contribute to the virtual
			// inventory, even if registered (Module B registration and
			// Module C eligibility are independent concerns).
			if (!a_eligibility.IsEligibleForVirtualInventory(containerRef)) {
				++containersExcluded;
				continue;
			}
			++containersInRange;

			EnumerateNonQuestContainerContents(containerRef, [&](RE::TESBoundObject* a_object, std::uint32_t a_count) {
				Engine::InventorySource source;
				source.isPlayer = false;
				source.sourceFormID = registered.formID;
				source.distance = distance;
				a_inventory.SetStock(ToItemRef(a_object), source, a_count);
			});
		}

		spdlog::info("VirtualInventorySync: rebuilt from player + {} container(s) within {:.0f} units "
					 "({} excluded: merchant/prison/corpse/ownership).",
			containersInRange, a_radius, containersExcluded);
	}
}
