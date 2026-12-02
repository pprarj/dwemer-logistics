// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Catalog constructible-object recipes and evaluate live conditions for the current station.

#include "RecipeCatalog.h"

#include "ItemRefFactory.h"

#include "RE/B/BGSConstructibleObject.h"
#include "RE/B/BGSKeyword.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESCondition.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESGlobal.h"

#include <cstdint>
#include <format>

namespace DwemerLogistics::EngineBound
{
	void RecipeCatalog::Build()
	{
		m_entries.clear();

		auto* dataHandler = RE::TESDataHandler::GetSingleton();
		if (!dataHandler) {
			spdlog::error("RecipeCatalog::Build: TESDataHandler singleton unavailable.");
			return;
		}

		const auto& cobjArray = dataHandler->GetFormArray<RE::BGSConstructibleObject>();

		for (auto* cobj : cobjArray) {
			if (!cobj || !cobj->createdItem) {
				continue;  // malformed record - nothing to craft
			}

			CatalogEntry entry;
			entry.source = cobj;
			entry.benchKeyword = cobj->benchKeyword;

			const char* benchKeywordEditorID = cobj->benchKeyword ? cobj->benchKeyword->GetFormEditorID() : nullptr;

			entry.cachedRecipe.sourceFormID = cobj->GetFormID();
			entry.cachedRecipe.resultItem = ToItemRef(cobj->createdItem);
			entry.cachedRecipe.resultCount = cobj->data.numConstructed > 0 ? cobj->data.numConstructed : 1;
			entry.cachedRecipe.benchKeyword = benchKeywordEditorID ? benchKeywordEditorID : "";
			entry.cachedRecipe.conditionsPassed = false;  // evaluated fresh in RecipesForBench

			// GetFile with no argument defaults to a_idx=-1, which
			// TESForm::GetFile resolves to array->back - the LAST (i.e.
			// winning override) source file, not the first/original master
			// GetFile(0) would give (confirmed reading TESForm.h - the same
			// distinction ItemRefFactory's GetFile(0) intentionally does NOT
			// make, since that call site wants original-author identity, not
			// override authorship).
			if (const auto* file = cobj->GetFile()) {
				entry.cachedRecipe.sourcePluginName = std::string(file->GetFilename());
			}

			cobj->requiredItems.ForEachContainerObject([&entry](RE::ContainerObject& a_entry) {
				if (a_entry.obj && a_entry.count > 0) {
					Engine::RecipeIngredient ingredient;
					ingredient.item = ToItemRef(a_entry.obj);
					ingredient.count = static_cast<std::uint32_t>(a_entry.count);
					entry.cachedRecipe.ingredients.push_back(std::move(ingredient));
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});

			m_entries.push_back(std::move(entry));
		}

		spdlog::info("RecipeCatalog: {} BGSConstructibleObject record(s) cataloged.", m_entries.size());
	}

	std::vector<Engine::Recipe> RecipeCatalog::RecipesForBench(RE::BGSKeyword* a_benchKeyword) const
	{
		std::vector<Engine::Recipe> results;
		if (!a_benchKeyword) {
			return results;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();

		for (const auto& entry : m_entries) {
			if (entry.benchKeyword != a_benchKeyword) {
				continue;
			}

			Engine::Recipe recipe = entry.cachedRecipe;
			// Same evaluation CanBeCreatedOnWorkbench performs (confirmed by
			// reading its source): no conditions block means "always allowed";
			// otherwise evaluate with the player as both action and target ref.
			recipe.conditionsPassed = !entry.source->conditions.head ||
				(player && entry.source->conditions.IsTrue(player, player));

			results.push_back(std::move(recipe));
		}

		return results;
	}

	void RecipeCatalog::LogConditionDetail(RE::BGSKeyword* a_benchKeyword) const
	{
		if (!a_benchKeyword) {
			return;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();

		for (const auto& entry : m_entries) {
			if (entry.benchKeyword != a_benchKeyword || !entry.source->conditions.head) {
				continue;
			}

			const bool passes = player && entry.source->conditions.IsTrue(player, player);
			if (passes) {
				continue;
			}

			std::string detail;
			for (auto* item = entry.source->conditions.head; item; item = item->next) {
				const auto functionID = item->data.functionData.function.underlying();
				const auto opCode = static_cast<int>(static_cast<RE::CONDITION_ITEM_DATA::OpCode>(item->data.flags.opCode));

				std::string comparisonDetail;
				if (item->data.flags.global) {
					if (auto* global = item->data.comparisonValue.g) {
						const std::string globalLabel = global->GetFormEditorID()[0] != '\0'
							? global->GetFormEditorID()
							: std::format("formID {:#010x}", global->GetFormID());
						comparisonDetail = std::format("global {} = {:.2f}", globalLabel, global->value);
					} else {
						comparisonDetail = "global (null)";
					}
				} else {
					comparisonDetail = std::format("{:.2f}", item->data.comparisonValue.f);
				}

				std::string paramDetail;
				if (item->data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetItemCount) {
					if (auto* itemForm = static_cast<RE::TESForm*>(item->data.functionData.params[0])) {
						paramDetail = std::format(" item=formID {:#010x}", itemForm->GetFormID());
					}
				} else if (item->data.functionData.params[0]) {
					paramDetail = std::format(" param1={:#x}",
						reinterpret_cast<std::uintptr_t>(item->data.functionData.params[0]));
				}

				if (!detail.empty()) {
					detail += " ";
				}
				detail += std::format(
					"[func={} op={} cmp={}{}]", functionID, opCode, comparisonDetail, paramDetail);
			}

			spdlog::debug("RecipeCatalog: recipe formID {:#010x} (-> {}) HIDDEN by condition(s): {}",
				entry.cachedRecipe.sourceFormID,
				!entry.cachedRecipe.resultItem.editorID.empty()
					? entry.cachedRecipe.resultItem.editorID
					: std::format("formID {:#010x}", entry.cachedRecipe.resultItem.formID),
				detail);
		}
	}
}
