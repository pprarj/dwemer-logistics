// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Send the engine ItemCrafted event to update crafting statistics and listeners.
// Observed vanilla flags are unk08=1, unk09=0, unk0A=0 for alchemy, weapons and armor.
// Setting unk0A=1 incorrectly counts Stalhrim items; do not combine with IncrementStat.

#pragma once

#include "RE/F/FunctionArguments.h"
#include "RE/I/IStackCallbackFunctor.h"
#include "RE/V/VirtualMachine.h"

#include <cstdint>
#include <string>

#include "RE/I/ItemCrafted.h"
#include "RE/T/TESForm.h"

namespace DwemerLogistics::EngineBound
{
	// Temporary event-probe bookkeeping was removed; the vanilla event itself is unchanged.

	enum class CraftedKind { kAlchemy, kWeaponSmithing, kArmorSmithing };

	inline void SendItemCraftedEvent(RE::TESForm* a_item, CraftedKind a_kind)
	{
		auto* source = RE::ItemCrafted::GetEventSource();
		if (!source || !a_item) {
			spdlog::warn("StatEvent: no ItemCrafted event source or no item - event not sent.");
			return;
		}
		RE::ItemCrafted::Event event{};
		event.item = a_item;
		event.unk08 = true;
		event.unk09 = false;
		// the vanilla bench was captured sending unk0A = 0 for weapons too ; unk0A = 1
		// made the engine count the item as Stalhrim-crafted. The header comment is wrong here.
		event.unk0A = false;
		source->SendEvent(&event);
		spdlog::info("StatEvent: ItemCrafted sent for {:#010x} '{}' ({}), flags {}{}{}.", a_item->GetFormID(),
			a_item->GetName(),
			a_kind == CraftedKind::kAlchemy ? "alchemy" : (a_kind == CraftedKind::kWeaponSmithing ? "weapon" : "armor"),
			event.unk08 ? 1 : 0, event.unk09 ? 1 : 0, event.unk0A ? 1 : 0);
	}

	// Returns true if the call was queued on the VM (not that the stat moved).
	inline bool IncrementVanillaStat(const char* a_statName, std::int32_t a_amount)
	{
		auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		if (!vm || !a_statName || a_amount <= 0) {
			spdlog::warn("VanillaStat: cannot increment '{}' (no VM or bad amount).", a_statName ? a_statName : "(null)");
			return false;
		}
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> noCallback;
		auto* args = RE::MakeFunctionArguments(std::string(a_statName), std::int32_t(a_amount));
		const bool queued = vm->DispatchStaticCall("Game", "IncrementStat", args, noCallback);
		spdlog::info("VanillaStat: Game.IncrementStat('{}', {}) {}.", a_statName, a_amount,
			queued ? "queued on the VM" : "REFUSED by the VM");
		return queued;
	}
}
