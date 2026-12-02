// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Build pure ingredient/effect snapshots from live game records.

#include "AlchemyKnowledgeBuilder.h"

#include "Engine/VirtualInventory.h"

#include "RE/E/Effect.h"
#include "RE/E/EffectSetting.h"
#include "RE/I/IngredientItem.h"
#include "RE/T/TESForm.h"

namespace DwemerLogistics::EngineBound
{
	std::vector<Engine::AlchemyIngredientKnowledge> BuildAlchemyIngredientKnowledge(
		const Engine::VirtualInventory& a_virtualInventory)
	{
		std::vector<Engine::AlchemyIngredientKnowledge> result;

		for (const auto& item : a_virtualInventory.KnownItems()) {
			if (item.formID == 0) {
				continue;
			}
			auto* form = RE::TESForm::LookupByID(item.formID);
			auto* ingredient = form ? form->As<RE::IngredientItem>() : nullptr;
			if (!ingredient) {
				continue;
			}

			Engine::AlchemyIngredientKnowledge knowledge;
			knowledge.item = item;
			for (auto* effect : ingredient->effects) {
				if (effect && effect->baseEffect) {
					knowledge.effectFormIDs.push_back(effect->baseEffect->GetFormID());
				}
			}
			result.push_back(std::move(knowledge));
		}

		return result;
	}
}
