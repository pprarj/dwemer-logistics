// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Game-thread alchemy execution and FIFO queue over the virtual inventory.
// Retain created-object manager references until revert to keep delivered forms alive.
// Potion and poison holders use the manager policy; never trust AddPoison return layout.

#include "AlchemyCraftExecutor.h"
#include "VanillaStat.h"

#include "ItemRefFactory.h"

#include "SKSE/API.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueOwner.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSCreatedObjectManager.h"
#include "RE/B/BGSPerk.h"
#include "RE/E/Effect.h"
#include "RE/E/EffectSetting.h"
#include "RE/I/IngredientItem.h"
#include "RE/I/ItemRemoveReason.h"
#include "RE/M/MenuOpenCloseEvent.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SendHUDMessage.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include <chrono>
#include <format>
#include <string>

namespace DwemerLogistics::EngineBound
{
	namespace
	{
		// A gap between two Tick calls longer than this means the Alchemy tab
		// stopped rendering (a frame is ~16 ms) -, log only.
		constexpr long long kTickGapMs = 500;

		long long NowMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now().time_since_epoch())
				.count();
		}

		// Alchemy formula coefficients follow the public UESP Alchemy Effects reference.
		// Perk FormIDs below remain guarded by lookup and null checks.
		constexpr std::uint32_t kAlchemistRank1FormID = 0x000be127;
		constexpr std::uint32_t kAlchemistRank2FormID = 0x000c07ca;
		constexpr std::uint32_t kAlchemistRank3FormID = 0x000c07cb;
		constexpr std::uint32_t kAlchemistRank4FormID = 0x000c07cc;
		constexpr std::uint32_t kAlchemistRank5FormID = 0x000c07cd;
		constexpr std::uint32_t kPhysicianPerkFormID = 0x00058215;
		constexpr std::uint32_t kBenefactorPerkFormID = 0x00058216;
		constexpr std::uint32_t kPoisonerPerkFormID = 0x00058217;

		// Keyword EditorIDs, also from the same UESP page (given there as
		// inline comments next to each FormID) - resolved by EditorID in
		// runtime per, so no keyword FormID needs to be
		// hardcoded at all.
		constexpr const char* kBeneficialKeyword = "MagicAlchBeneficial";
		constexpr const char* kHarmfulKeyword = "MagicAlchHarmful";
		constexpr const char* kRestoreHealthKeyword = "MagicAlchRestoreHealth";
		constexpr const char* kRestoreMagickaKeyword = "MagicAlchRestoreMagicka";
		constexpr const char* kRestoreStaminaKeyword = "MagicAlchRestoreStamina";

		RE::TESObjectREFR* ResolveSource(const Engine::InventorySource& a_source, RE::PlayerCharacter* a_player)
		{
			if (a_source.isPlayer) {
				return a_player;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_source.sourceFormID);
		}

		// real count of one item in any reference's inventory (player or
		// container) - GetItemCount lives on Actor only.
		std::int32_t RealCount(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_obj)
		{
			if (!a_ref || !a_obj) {
				return 0;
			}
			const auto counts = a_ref->GetInventoryCounts(
				[a_obj](RE::TESBoundObject& a_candidate) { return &a_candidate == a_obj; });
			const auto it = counts.find(a_obj);
			return it == counts.end() ? 0 : it->second;
		}

		// Same pattern EngineBound::CraftExecutor::ResolveBoundObject already
		// uses for its own consume callback - needed here too since the
		// queue's ConsumeFn only ever receives an Engine::ItemRef (identity),
		// never the original RE::IngredientItem* the player selected.
		RE::TESBoundObject* ResolveBoundObject(const Engine::ItemRef& a_item)
		{
			if (a_item.formID == 0) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESBoundObject>(a_item.formID);
		}

		// display-only label for an ad-hoc alchemy order
		// (there is no fixed Recipe/COBJ to name it after - the real
		// AlchemyItem is only interned once the first unit is produced).
		std::string BuildOrderLabel(const std::vector<RE::IngredientItem*>& a_ingredientForms)
		{
			std::string label;
			for (auto* form : a_ingredientForms) {
				if (!label.empty()) {
					label += " + ";
				}
				label += (form && form->GetName()[0] != '\0') ? form->GetName() : "?";
			}
			return label;
		}
	}

	void AlchemyCraftExecutor::Initialize(double a_secondsPerUnit)
	{
		m_queue = Engine::CraftQueue(a_secondsPerUnit);

		m_alchemistRanks[0] = RE::TESForm::LookupByID<RE::BGSPerk>(kAlchemistRank1FormID);
		m_alchemistRanks[1] = RE::TESForm::LookupByID<RE::BGSPerk>(kAlchemistRank2FormID);
		m_alchemistRanks[2] = RE::TESForm::LookupByID<RE::BGSPerk>(kAlchemistRank3FormID);
		m_alchemistRanks[3] = RE::TESForm::LookupByID<RE::BGSPerk>(kAlchemistRank4FormID);
		m_alchemistRanks[4] = RE::TESForm::LookupByID<RE::BGSPerk>(kAlchemistRank5FormID);
		m_physicianPerk = RE::TESForm::LookupByID<RE::BGSPerk>(kPhysicianPerkFormID);
		m_benefactorPerk = RE::TESForm::LookupByID<RE::BGSPerk>(kBenefactorPerkFormID);
		m_poisonerPerk = RE::TESForm::LookupByID<RE::BGSPerk>(kPoisonerPerkFormID);

		// none of these 8 FormIDs were ever confirmed
		// against a real record (no SSEEdit access). A crash was traced to
		// somewhere around the Alchemist rank HasPerk checks - logging the
		// resolved name/editorID of every perk that DID resolve (type-checked
		// by LookupByID<BGSPerk> already, so it is a real BGSPerk - but that
		// does not mean it is the RIGHT one) so a wrong FormID pointing at
		// some unrelated real perk is visible in the log without needing the
		// crash to happen again.
		for (std::size_t i = 0; i < 5; ++i) {
			if (m_alchemistRanks[i]) {
				spdlog::info("AlchemyCraftExecutor: Alchemist rank {} resolved to '{}' (formID {:#010x}, editorID '{}').",
					i + 1, m_alchemistRanks[i]->GetName(), m_alchemistRanks[i]->GetFormID(),
					m_alchemistRanks[i]->GetFormEditorID());
			} else {
				spdlog::warn("AlchemyCraftExecutor: Alchemist perk rank {} not found - "
							 "treated as not unlocked.",
					i + 1);
			}
		}
		if (m_physicianPerk) {
			spdlog::info("AlchemyCraftExecutor: Physician perk resolved to '{}' (formID {:#010x}, editorID '{}').",
				m_physicianPerk->GetName(), m_physicianPerk->GetFormID(), m_physicianPerk->GetFormEditorID());
		} else {
			spdlog::warn("AlchemyCraftExecutor: Physician perk not found - treated as not unlocked.");
		}
		if (m_benefactorPerk) {
			spdlog::info("AlchemyCraftExecutor: Benefactor perk resolved to '{}' (formID {:#010x}, editorID '{}').",
				m_benefactorPerk->GetName(), m_benefactorPerk->GetFormID(), m_benefactorPerk->GetFormEditorID());
		} else {
			spdlog::warn("AlchemyCraftExecutor: Benefactor perk not found - treated as not unlocked.");
		}
		if (m_poisonerPerk) {
			spdlog::info("AlchemyCraftExecutor: Poisoner perk resolved to '{}' (formID {:#010x}, editorID '{}').",
				m_poisonerPerk->GetName(), m_poisonerPerk->GetFormID(), m_poisonerPerk->GetFormEditorID());
		} else {
			spdlog::warn("AlchemyCraftExecutor: Poisoner perk not found - treated as not unlocked.");
		}

		spdlog::info("AlchemyCraftExecutor: queue configured at {:.2f}s per produced unit ("
					 "shares crafting_queue.seconds_per_unit with Module A).",
			a_secondsPerUnit);
	}

	Engine::AlchemyEffectMeta AlchemyCraftExecutor::BuildEffectMeta(RE::EffectSetting* a_effect) const
	{
		Engine::AlchemyEffectMeta meta;
		if (!a_effect) {
			return meta;
		}

		using Flag = RE::EffectSetting::EffectSettingData::Flag;

		// Diagnostic logging (investigation - EXCEPTION_ACCESS_
		// VIOLATION crash, author's game, 2026-08-03): a crash happened
		// somewhere in this function/its callees while crafting from Blue
		// Mountain Flower + Blisterwort, with "Damage Magicka Regen" in the
		// register dump. No confirmed root cause from the crash log alone (no
		// symbols/debugger available in the development environment) - logging every
		// step here so the NEXT crash's last log line pinpoints exactly which
		// call faulted, instead of guessing again.
		spdlog::info("AlchemyCraftExecutor::BuildEffectMeta: entering for formID {:#010x} ('{}').",
			a_effect->GetFormID(), a_effect->GetFormEditorID());

		meta.effectFormID = a_effect->GetFormID();
		meta.baseCost = a_effect->data.baseCost;
		meta.noMagnitude = a_effect->data.flags.any(Flag::kNoMagnitude);
		meta.noDuration = a_effect->data.flags.any(Flag::kNoDuration);
		meta.powerAffectsMagnitude = a_effect->data.flags.any(Flag::kPowerAffectsMagnitude);
		meta.powerAffectsDuration = a_effect->data.flags.any(Flag::kPowerAffectsDuration);
		spdlog::info("AlchemyCraftExecutor::BuildEffectMeta: flags/cost read OK, numKeywords={}, checking "
					 "isBeneficial...",
			a_effect->GetNumKeywords());
		meta.isBeneficial = a_effect->HasKeywordString(kBeneficialKeyword);
		spdlog::info("AlchemyCraftExecutor::BuildEffectMeta: isBeneficial={} OK, checking isHarmful...",
			meta.isBeneficial);
		meta.isHarmful = a_effect->HasKeywordString(kHarmfulKeyword);
		spdlog::info(
			"AlchemyCraftExecutor::BuildEffectMeta: isHarmful={} OK, checking RestoreHealth...", meta.isHarmful);
		const bool restoreHealth = a_effect->HasKeywordString(kRestoreHealthKeyword);
		spdlog::info("AlchemyCraftExecutor::BuildEffectMeta: RestoreHealth={} OK, checking RestoreMagicka...",
			restoreHealth);
		const bool restoreMagicka = a_effect->HasKeywordString(kRestoreMagickaKeyword);
		spdlog::info("AlchemyCraftExecutor::BuildEffectMeta: RestoreMagicka={} OK, checking RestoreStamina...",
			restoreMagicka);
		const bool restoreStamina = a_effect->HasKeywordString(kRestoreStaminaKeyword);
		spdlog::info("AlchemyCraftExecutor::BuildEffectMeta: RestoreStamina={} OK, done for formID {:#010x}.",
			restoreStamina, a_effect->GetFormID());
		meta.boostedByPhysician = restoreHealth || restoreMagicka || restoreStamina;
		return meta;
	}

	Engine::AlchemyPerkState AlchemyCraftExecutor::BuildPerkState(RE::PlayerCharacter* a_player) const
	{
		Engine::AlchemyPerkState state;
		if (!a_player) {
			return state;
		}

		// /  : root cause confirmed by reading
		// RE/A/Actor.h - Actor declares "public ActorValueOwner" as a real
		// C++ base class, but the REAL offset of that subobject inside the
		// game's Actor struct differs between pre-1.6.629 and AE 1.6.629+
		// (RUNTIME_CAST_ACCESSOR_VERSIONED(ActorValueOwner, AsActorValueOwner,
		// SKSE::RUNTIME_SSE_1_6_629, 0xB0, 0xB8) says so explicitly). Calling
		// a_player->GetActorValue(...)/GetBaseActorValue(...) directly uses
		// the this-pointer adjustment the COMPILER bakes in at compile time
		// for the "public ActorValueOwner" base - a single fixed offset that
		// cannot be correct for both runtimes in the same binary. On the
		// runtime where it's wrong, the call reads a garbage vtable pointer
		// 8 bytes off from the real one and crashes on the virtual dispatch -
		// exactly the observed fault (vtable slot 3 = GetBaseActorValue,
		// byte offset 0x18, matches "call [rax+0x18]" in the crash dump).
		// Fix: go through Actor::AsActorValueOwner, which applies the
		// correct offset at RUNTIME by checking the actual game version
		// (REL::RelocateMemberIfNewer) instead of trusting the compiler's
		// static layout.
		spdlog::info("AlchemyCraftExecutor::BuildPerkState: entering, resolving ActorValueOwner via "
					 "AsActorValueOwner()...");
		auto* avOwner = a_player->AsActorValueOwner();
		if (!avOwner) {
			spdlog::error("AlchemyCraftExecutor::BuildPerkState: AsActorValueOwner() returned null - "
						  "alchemySkill/fortifyAlchemyPercent default to 0.");
			state.alchemySkill = 0.0f;
			state.fortifyAlchemyPercent = 0.0f;
		} else {
			spdlog::info("AlchemyCraftExecutor::BuildPerkState: AsActorValueOwner OK, reading alchemySkill...");
			state.alchemySkill = avOwner->GetBaseActorValue(RE::ActorValue::kAlchemy);
			spdlog::info(
				"AlchemyCraftExecutor::BuildPerkState: alchemySkill={} OK, reading fortifyAlchemyPercent...",
				state.alchemySkill);
			state.fortifyAlchemyPercent = avOwner->GetActorValue(RE::ActorValue::kAlchemyModifier);
			spdlog::info(
				"AlchemyCraftExecutor::BuildPerkState: fortifyAlchemyPercent={} OK, checking Alchemist ranks...",
				state.fortifyAlchemyPercent);
		}

		for (std::size_t rankIndex = 5; rankIndex >= 1; --rankIndex) {
			auto* perk = m_alchemistRanks[rankIndex - 1];
			spdlog::info("AlchemyCraftExecutor::BuildPerkState: rank {} perk pointer is {}.", rankIndex,
				perk ? "non-null" : "null");
			if (perk && a_player->HasPerk(perk)) {
				spdlog::info("AlchemyCraftExecutor::BuildPerkState: rank {} HasPerk OK, player has it.", rankIndex);
				state.alchemistPerkPercent = static_cast<std::uint32_t>(rankIndex) * 20;
				break;
			}
			spdlog::info("AlchemyCraftExecutor::BuildPerkState: rank {} HasPerk OK (or skipped, null perk).",
				rankIndex);
		}
		spdlog::info("AlchemyCraftExecutor::BuildPerkState: Alchemist rank check OK ({}%). Checking Physician...",
			state.alchemistPerkPercent);

		state.hasPhysicianPerk = m_physicianPerk && a_player->HasPerk(m_physicianPerk);
		spdlog::info("AlchemyCraftExecutor::BuildPerkState: Physician={} OK, checking Benefactor...",
			state.hasPhysicianPerk);
		state.hasBenefactorPerk = m_benefactorPerk && a_player->HasPerk(m_benefactorPerk);
		spdlog::info("AlchemyCraftExecutor::BuildPerkState: Benefactor={} OK, checking Poisoner...",
			state.hasBenefactorPerk);
		state.hasPoisonerPerk = m_poisonerPerk && a_player->HasPerk(m_poisonerPerk);
		spdlog::info("AlchemyCraftExecutor::BuildPerkState: done (physician={}, benefactor={}, poisoner={}).",
			state.hasPhysicianPerk, state.hasBenefactorPerk, state.hasPoisonerPerk);

		return state;
	}

	AlchemyCraftExecutor::EffectGatherResult AlchemyCraftExecutor::GatherEffects(
		const std::vector<RE::IngredientItem*>& a_ingredientForms) const
	{
		EffectGatherResult gathered;
		for (auto* ingredient : a_ingredientForms) {
			if (!ingredient) {
				continue;
			}
			Engine::AlchemyIngredient engineIngredient;
			for (auto* effect : ingredient->effects) {
				if (!effect || !effect->baseEffect) {
					continue;
				}

				Engine::IngredientEffectEntry entry;
				entry.effectFormID = effect->baseEffect->GetFormID();
				entry.magnitude = effect->effectItem.magnitude;
				entry.duration = effect->effectItem.duration;
				entry.cost = effect->cost;
				engineIngredient.effects.push_back(entry);

				if (!gathered.effectMeta.contains(entry.effectFormID)) {
					gathered.effectMeta[entry.effectFormID] = BuildEffectMeta(effect->baseEffect);
				}
			}
			gathered.engineIngredients.push_back(std::move(engineIngredient));
		}
		return gathered;
	}

	// proof marker: BGSCreatedObjectManager's own refCount for a created
	// potion/poison (CreatedMagicItemData::refCount), looked up by FormID so it
	// is safe to call after the holder released the item.
	static void LogCreatedRefCount(const char* a_tag, std::uint32_t a_formID, bool a_poison)
	{
		auto* manager = RE::BGSCreatedObjectManager::GetSingleton();
		if (!manager) {
			return;
		}
		auto& table = a_poison ? manager->poisons : manager->potions;
		const auto it = table.find(a_formID);
		if (it == table.end()) {
			spdlog::info("AlchemyCraftExecutor: created-object table ({}) {}: form {:#010x} NOT in the table.",
				a_poison ? "poisons" : "potions", a_tag, a_formID);
		} else {
			spdlog::info("AlchemyCraftExecutor: created-object table ({}) {}: form {:#010x} refCount {}.",
				a_poison ? "poisons" : "potions", a_tag, a_formID, it->second.refCount);
		}
	}

	// Measured at Alchemy level 15: vanilla Restore Health value 18 gave +16.2063 XP;
	// Damage Health value 3 gave +2.70 across 50 units. AddSkillExperience applies
	// the 0.9 factor itself (request 2.7 -> 2.43, 16.2 -> 14.58). Pass the plain value.
	static constexpr float kAlchemyXpPerGold = 1.0f;

	static float ReadAlchemyXp(RE::PlayerCharacter* a_player)
	{
		auto* skills = a_player ? a_player->GetInfoRuntimeData().skills : nullptr;
		if (!skills || !skills->data) {
			return -1.0f;
		}
		return skills->data->skills[RE::PlayerCharacter::PlayerSkills::Data::Skills::kAlchemy].xp;
	}

	static void GrantAlchemyXp(RE::PlayerCharacter* a_player, const RE::AlchemyItem* a_item)
	{
		if (!a_player || !a_item) {
			return;
		}
		// On 1.7.104, rounded GetGoldValue underpaid XP (10.50 versus 11.24 for a potion,
		// 1.50 versus 2.00 for poison). Use CalculateTotalGoldValue for the float value.
		// ASSUMPTION: this matches the bench input; log integer/float values and XP delta.
		const float unrounded = a_item->CalculateTotalGoldValue(nullptr);
		const float amount = unrounded * kAlchemyXpPerGold;
		const float before = ReadAlchemyXp(a_player);
		a_player->AddSkillExperience(RE::ActorValue::kAlchemy, amount);
		const float after = ReadAlchemyXp(a_player);
		spdlog::info("AlchemyCraftExecutor: granted {:.4f} Alchemy xp (value {:.4f}, int value {} x {}); xp {:.4f} -> {:.4f} (delta {:.4f}).",
			amount, unrounded, a_item->GetGoldValue(), kAlchemyXpPerGold, before, after, after - before);
		// the vanilla bench raises "Potions/Poisons Mixed" and fires the tracked-stat
		// event through the engine's ItemCrafted handler; send the same event.
		SendItemCraftedEvent(const_cast<RE::AlchemyItem*>(a_item), CraftedKind::kAlchemy);
	}

	void AlchemyCraftExecutor::RetainDelivered(RE::CreatedObjPtr<RE::AlchemyItem>&& a_holder, bool a_isPoison)
	{
		const auto* item = a_holder.get();
		if (!item) {
			return;
		}
		RetainedItem entry;
		entry.formID = item->GetFormID();
		entry.isPoison = a_isPoison;
		entry.holder = std::move(a_holder);
		m_retained.push_back(std::move(entry));
		LogCreatedRefCount("M3 retained", m_retained.back().formID, a_isPoison);
	}

	void AlchemyCraftExecutor::AuditRetained(const char* a_tag) const
	{
		spdlog::info("AlchemyCraftExecutor: M4 audit ({}): {} retained item(s).", a_tag, m_retained.size());
		for (const auto& entry : m_retained) {
			LogCreatedRefCount("M4", entry.formID, entry.isPoison);
		}
	}

	void AlchemyCraftExecutor::AbandonRetained()
	{
		if (m_retained.empty()) {
			return;
		}
		spdlog::info("AlchemyCraftExecutor: revert - abandoning {} retained created item reference(s) without release.",
			m_retained.size());
		// Intentional leak: destroying the holders would DecrementRef on pointers
		// the reverted manager no longer owns.
		new std::vector<RetainedItem>(std::move(m_retained));
		m_retained.clear();
	}

	RE::AlchemyItem* AlchemyCraftExecutor::CreatePotionOrPoison(
		const Engine::AlchemyResult& a_result, RE::CreatedObjPtr<RE::AlchemyItem>& a_potionHolder,
		RE::CreatedObjPtr<RE::AlchemyItem>& a_poisonHolder) const
	{
		auto* createdObjectManager = RE::BGSCreatedObjectManager::GetSingleton();
		if (!createdObjectManager) {
			spdlog::error("AlchemyCraftExecutor: BGSCreatedObjectManager singleton unavailable.");
			return nullptr;
		}

		RE::BSTArray<RE::Effect> finalEffects;
		for (const auto& effect : a_result.effects) {
			RE::Effect craftedEffect;
			craftedEffect.baseEffect = RE::TESForm::LookupByID<RE::EffectSetting>(effect.effectFormID);
			craftedEffect.effectItem.magnitude = effect.magnitude;
			craftedEffect.effectItem.duration = effect.duration;
			craftedEffect.cost = effect.cost;
			finalEffects.push_back(craftedEffect);
		}

		RE::AlchemyItem* createdItem = nullptr;
		if (a_result.isPoison) {
			// the 1.6.1170 crash log showed AddPoison's return value
			// reaching AddObjectToContainer as 0x1. Take the pointer from the
			// out-param (the caller keeps it alive) and only log the return.
			// same single-pointer layout as the header's default-policy
			// parameter (sizeof == 8, one pointer at +0); only the ref policy
			// applied when the holder dies differs.
			static_assert(sizeof(RE::CreatedObjPtr<RE::AlchemyItem>) == sizeof(RE::BSTSmartPointer<RE::AlchemyItem>));
			const auto returned = createdObjectManager->AddPoison(
				reinterpret_cast<RE::BSTSmartPointer<RE::AlchemyItem>&>(a_poisonHolder), finalEffects);
			createdItem = a_poisonHolder.get();
			spdlog::info("AlchemyCraftExecutor: AddPoison returned {:#x}, out-param holds {:#x}.",
				reinterpret_cast<std::uintptr_t>(returned), reinterpret_cast<std::uintptr_t>(createdItem));
			if (reinterpret_cast<std::uintptr_t>(createdItem) < 0x10000) {
				spdlog::error("AlchemyCraftExecutor: AddPoison out-param is not a valid pointer, poison not delivered.");
				return nullptr;
			}
		} else {
			createdObjectManager->AddPotion(a_potionHolder, finalEffects);
			createdItem = a_potionHolder.get();
		}

		if (!createdItem) {
			spdlog::error("AlchemyCraftExecutor: BGSCreatedObjectManager did not return an item.");
		} else {
			LogCreatedRefCount("M1 holder alive, before add to player", createdItem->GetFormID(), a_result.isPoison);
		}
		return createdItem;
	}

	void AlchemyCraftExecutor::LearnIngredientEffects(
		const std::vector<RE::IngredientItem*>& a_ingredientForms, const Engine::AlchemyResult& a_result) const
	{
		for (auto* ingredient : a_ingredientForms) {
			if (!ingredient) {
				continue;
			}
			for (const auto& effect : a_result.effects) {
				if (auto* effectSetting = RE::TESForm::LookupByID<RE::EffectSetting>(effect.effectFormID)) {
					ingredient->LearnEffect(effectSetting);
				}
			}
		}
	}

	bool AlchemyCraftExecutor::Craft(
		const std::vector<RE::TESForm*>& a_selectedIngredients, Engine::VirtualInventory& a_virtualInventory)
	{
		if (a_selectedIngredients.size() < 2 || a_selectedIngredients.size() > 4) {
			spdlog::warn("AlchemyCraftExecutor: craft requires 2-4 ingredients, got {}.", a_selectedIngredients.size());
			return false;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			spdlog::error("AlchemyCraftExecutor: no PlayerCharacter singleton.");
			return false;
		}

		// Availability check for every ingredient BEFORE anything is
		// consumed.
		std::vector<Engine::ItemRef> ingredientRefs;
		std::vector<RE::IngredientItem*> ingredientForms;
		for (auto* form : a_selectedIngredients) {
			auto* ingredient = form ? form->As<RE::IngredientItem>() : nullptr;
			if (!ingredient) {
				spdlog::warn("AlchemyCraftExecutor: a selected form is not an ingredient - craft cancelled.");
				return false;
			}

			auto ref = ToItemRef(ingredient);
			if (a_virtualInventory.Available(ref) < 1) {
				spdlog::info("AlchemyCraftExecutor: '{}' not available in player inventory or nearby "
							 "registered containers - craft cancelled.",
					ref.editorID);
				return false;
			}
			ingredientRefs.push_back(ref);
			ingredientForms.push_back(ingredient);
		}

		const auto gathered = GatherEffects(ingredientForms);
		spdlog::info("AlchemyCraftExecutor::Craft: all ingredient effects gathered OK, building perk state.");

		const auto perkState = BuildPerkState(player);
		spdlog::info("AlchemyCraftExecutor::Craft: perk state OK, computing alchemy result.");
		const auto result = Engine::ComputeAlchemyResult(gathered.engineIngredients, gathered.effectMeta, perkState);
		if (!result) {
			spdlog::info("AlchemyCraftExecutor: selected ingredients share no effect - nothing to craft.");
			return false;
		}

		// Plan consumption for every ingredient (player first, then
		// containers by ascending distance -) BEFORE
		// removing anything for real, so a craft either fully succeeds or
		// touches nothing.
		std::vector<std::vector<Engine::VirtualInventory::ConsumeStep>> plans;
		for (const auto& ref : ingredientRefs) {
			auto plan = a_virtualInventory.PlanConsumption(ref, 1);
			if (!plan) {
				spdlog::error("AlchemyCraftExecutor: availability for '{}' changed mid-check - craft cancelled "
							 "before removing anything.",
					ref.editorID);
				return false;
			}
			plans.push_back(std::move(*plan));
		}

		// Now remove for real and update the snapshot to match.
		for (std::size_t i = 0; i < ingredientForms.size(); ++i) {
			for (const auto& step : plans[i]) {
				auto* sourceRef = ResolveSource(step.source, player);
				if (!sourceRef) {
					spdlog::error("AlchemyCraftExecutor: could not resolve consumption source for '{}' - "
								 "some ingredients may already be removed, see log above.",
						ingredientRefs[i].editorID);
					continue;
				}
				sourceRef->RemoveItem(ingredientForms[i], static_cast<std::int32_t>(step.count),
					RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			}
			a_virtualInventory.ApplyConsumption(ingredientRefs[i], plans[i]);
		}

		// potionHolder must outlive the AddObjectToContainer call
		// below - for potions it is the only reference keeping
		// BGSCreatedObjectManager from destroying the item right after
		// creation (see CreatePotionOrPoison's declaration).
		RE::CreatedObjPtr<RE::AlchemyItem> potionHolder;
		RE::CreatedObjPtr<RE::AlchemyItem> poisonHolder;
		auto* createdItem = CreatePotionOrPoison(*result, potionHolder, poisonHolder);
		if (!createdItem) {
			spdlog::error("AlchemyCraftExecutor: ingredients were already consumed, but no item could be created.");
			return false;
		}

		player->AddObjectToContainer(createdItem, nullptr, 1, nullptr);
		LogCreatedRefCount("M2 after add to player", createdItem->GetFormID(), result->isPoison);
		spdlog::info("AlchemyCraftExecutor: crafted 1 x '{}' ({}) from {} ingredient(s).", createdItem->GetName(),
			result->isPoison ? "poison" : "potion", ingredientForms.size());
		LearnIngredientEffects(ingredientForms, *result);
		GrantAlchemyXp(player, createdItem);
		RetainDelivered(result->isPoison ? std::move(poisonHolder) : std::move(potionHolder), result->isPoison);

		return true;
	}

	std::optional<std::size_t> AlchemyCraftExecutor::EnqueueCraft(
		const std::vector<RE::TESForm*>& a_selectedIngredients, std::uint32_t a_quantity)
	{
		if (a_selectedIngredients.size() < 2 || a_selectedIngredients.size() > 4) {
			spdlog::warn(
				"AlchemyCraftExecutor::EnqueueCraft: requires 2-4 ingredients, got {}.", a_selectedIngredients.size());
			return std::nullopt;
		}
		if (a_quantity == 0) {
			spdlog::warn("AlchemyCraftExecutor::EnqueueCraft: quantity must be >= 1.");
			return std::nullopt;
		}

		std::vector<RE::IngredientItem*> ingredientForms;
		for (auto* form : a_selectedIngredients) {
			auto* ingredient = form ? form->As<RE::IngredientItem>() : nullptr;
			if (!ingredient) {
				spdlog::warn("AlchemyCraftExecutor::EnqueueCraft: a selected form is not an ingredient - not "
							 "enqueued.");
				return std::nullopt;
			}
			ingredientForms.push_back(ingredient);
		}

		// existence of a shared effect is a static
		// property of the ingredient records, never affected by perk state
		// (AlchemyEffect.cpp's `candidate.count >= 2` check) - a neutral,
		// zeroed AlchemyPerkState is safe here.
		const auto gathered = GatherEffects(ingredientForms);
		if (!Engine::ComputeAlchemyResult(gathered.engineIngredients, gathered.effectMeta, Engine::AlchemyPerkState{})) {
			spdlog::info("AlchemyCraftExecutor::EnqueueCraft: selected ingredients share no effect - not enqueued.");
			return std::nullopt;
		}

		const auto label = BuildOrderLabel(ingredientForms);

		Engine::Recipe recipe;
		recipe.resultCount = 1;
		recipe.conditionsPassed = true;
		recipe.resultItem.editorID = label;
		for (auto* ingredient : ingredientForms) {
			recipe.ingredients.push_back({ ToItemRef(ingredient), 1 });
		}

		const auto orderId = m_queue.Enqueue(std::move(recipe), a_quantity);
		std::string formIDs;
		for (auto* ingredient : ingredientForms) {
			formIDs += std::format("{}{:#010x}", formIDs.empty() ? "" : ",", ingredient->GetFormID());
		}
		spdlog::info("AlchemyCraftExecutor::EnqueueCraft: enqueued order {} ({} unit(s), {} ingredient(s): '{}', "
					 "formIDs {}); queue now holds {} order(s).",
			orderId, a_quantity, ingredientForms.size(), label, formIDs, m_queue.Orders().size());
		return orderId;
	}

	bool AlchemyCraftExecutor::Cancel(std::size_t a_orderId)
	{
		const auto cancelled = m_queue.Cancel(a_orderId);
		spdlog::info("AlchemyCraftExecutor::Cancel: order {} {}.", a_orderId, cancelled ? "cancelled" : "not found");
		return cancelled;
	}
	void AlchemyCraftExecutor::Pause() { m_queue.Pause(); }
	void AlchemyCraftExecutor::Resume() { m_queue.Resume(); }
	bool AlchemyCraftExecutor::IsEmpty() const { return m_queue.IsEmpty(); }
	void AlchemyCraftExecutor::SetSecondsPerUnit(double a_secondsPerUnit) { m_queue.SetSecondsPerUnit(a_secondsPerUnit); }
	const Engine::CraftQueue& AlchemyCraftExecutor::Queue() const { return m_queue; }

	AlchemyCraftExecutor::UnitContext AlchemyCraftExecutor::CurrentUnit() const
	{
		UnitContext ctx;
		if (!m_queue.IsEmpty()) {
			const auto& order = m_queue.Orders().front();
			ctx.orderId = order.id;
			ctx.unit = order.quantityCompleted + 1;
			ctx.total = order.quantityRequested;
		}
		return ctx;
	}

	RE::BSEventNotifyControl AlchemyCraftExecutor::ProcessEvent(
		const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
	{
		// Log only. Fires solely while an order was pending AND the
		// queue was ticking a moment ago, so it is one line per menu change
		// that can interrupt production, never a per-frame line.
		if (a_event && m_pendingAtLastTick && NowMs() - m_lastTickMs.load() < 2 * kTickGapMs) {
			spdlog::info("AlchemyCraftExecutor: menu '{}' {} while order {} is {}/{} done ({} unit(s) pending) - the "
						 "queue only ticks while the Alchemy tab is rendered.",
				a_event->menuName.c_str(), a_event->opening ? "opened" : "closed", m_watchOrderId, m_watchCompleted,
				m_watchRequested, m_watchRequested - m_watchCompleted);
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	void AlchemyCraftExecutor::Tick(double a_deltaSeconds, Engine::VirtualInventory& a_virtualInventory)
	{
		if (m_queue.IsEmpty()) {
			m_pendingAtLastTick = false;
			m_wasBlocked = false;
			return;
		}

		// Continuity : Tick runs once per rendered frame of the
		// Alchemy tab, so a long gap with an order pending is the queue having
		// stopped (tab switched away, panel closed) and now resuming.
		const auto nowMs = NowMs();
		const auto lastMs = m_lastTickMs.load();
		if (m_pendingAtLastTick && lastMs != 0 && nowMs - lastMs > kTickGapMs) {
			spdlog::info("AlchemyCraftExecutor::Tick: resumed after {} ms without a Tick - order {} was {}/{} done "
						 "when it stopped ({} unit(s) pending).",
				nowMs - lastMs, m_watchOrderId, m_watchCompleted, m_watchRequested,
				m_watchRequested - m_watchCompleted);
		}
		m_lastTickMs = nowMs;
		m_unitsThisTick = 0;

		auto* player = RE::PlayerCharacter::GetSingleton();

		// the snapshot is only a plan. Before the queue trusts it for a
		// unit, confirm the real source still holds the ingredient; a stale
		// snapshot (e.g. the item was used at the vanilla Alchemy Lab) reports
		// 0 here so the queue blocks instead of producing for free, and asks the
		// UI to rebuild the snapshot.
		auto availability = [this, &a_virtualInventory, player](const Engine::ItemRef& a_item) -> std::uint32_t {
			const auto snapshot = a_virtualInventory.Available(a_item);
			if (snapshot == 0) {
				return 0;
			}
			auto* obj = ResolveBoundObject(a_item);
			const auto plan = a_virtualInventory.PlanConsumption(a_item, 1);
			if (!obj || !plan) {
				return snapshot;
			}
			for (const auto& step : *plan) {
				auto* sourceRef = ResolveSource(step.source, player);
				if (!sourceRef || RealCount(sourceRef, obj) < static_cast<std::int32_t>(step.count)) {
					if (!m_rebuildRequested) {
						spdlog::warn("AlchemyCraftExecutor: snapshot says {} x {:#010x} but source {:#010x} holds {} - "
									 "stale snapshot, unit NOT produced, rebuilding the virtual inventory.",
							snapshot, a_item.formID, step.source.sourceFormID,
							RealCount(sourceRef, obj));
					}
					m_rebuildRequested = true;
					return 0;
				}
			}
			return snapshot;
		};

		auto consume = [this, &a_virtualInventory, player](const Engine::ItemRef& a_item, std::uint32_t a_count) {
			const auto unit = CurrentUnit();
			auto* obj = ResolveBoundObject(a_item);
			if (!obj) {
				spdlog::error("AlchemyCraftExecutor::Tick: could not resolve ingredient '{}' to remove it.", a_item.editorID);
				spdlog::warn("AlchemyCraftExecutor: order {} unit {} of {}: ingredient {:#010x} not consumed "
							 "(unresolved).",
					unit.orderId, unit.unit, unit.total, a_item.formID);
				return;
			}

			const auto plan = a_virtualInventory.PlanConsumption(a_item, a_count);
			if (!plan) {
				spdlog::error(
					"AlchemyCraftExecutor::Tick: availability for '{}' changed mid-tick.", a_item.editorID);
				spdlog::warn("AlchemyCraftExecutor: order {} unit {} of {}: ingredient {:#010x} not consumed "
							 "(availability changed).",
					unit.orderId, unit.unit, unit.total, a_item.formID);
				return;
			}

			const auto before = a_virtualInventory.Available(a_item);
			// real counts across the planned sources, for the log line.
			const auto realCount = [&]() {
				std::int64_t total = 0;
				for (const auto& step : *plan) {
					if (auto* ref = ResolveSource(step.source, player)) {
						total += RealCount(ref, obj);
					}
				}
				return total;
			};
			const auto realBefore = realCount();
			for (const auto& step : *plan) {
				auto* sourceRef = ResolveSource(step.source, player);
				if (!sourceRef) {
					spdlog::error(
						"AlchemyCraftExecutor::Tick: could not resolve consumption source for '{}'.", a_item.editorID);
					spdlog::warn("AlchemyCraftExecutor: order {} unit {} of {}: part of ingredient {:#010x} not "
								 "consumed (source {:#010x} unresolved).",
						unit.orderId, unit.unit, unit.total, a_item.formID, step.source.sourceFormID);
					continue;
				}
				sourceRef->RemoveItem(
					obj, static_cast<std::int32_t>(step.count), RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			}
			a_virtualInventory.ApplyConsumption(a_item, *plan);
			const auto realAfter = realCount();
			spdlog::info("AlchemyCraftExecutor: order {} unit {} of {}: consumed {} x {:#010x} '{}' "
						 "(available {} -> {}; real {} -> {}).",
				unit.orderId, unit.unit, unit.total, a_count, a_item.formID, obj->GetName(), before,
				a_virtualInventory.Available(a_item), realBefore, realAfter);
			if (realBefore - realAfter < static_cast<std::int64_t>(a_count)) {
				spdlog::warn("AlchemyCraftExecutor: order {} unit {} of {}: ingredient {:#010x} real count fell by "
							 "{} but {} were due.",
					unit.orderId, unit.unit, unit.total, a_item.formID, realBefore - realAfter, a_count);
			}
		};

		auto produce = [this, player](const Engine::Recipe& a_recipe, std::uint32_t /*a_unitCount*/) {
			const auto unit = CurrentUnit();
			++m_unitsThisTick;

			// One line when a unit was consumed and cannot reach the player: the
			// defect line, readable on its own.
			const auto notDelivered = [unit](const char* a_reason) {
				spdlog::warn("AlchemyCraftExecutor: order {} unit {} of {} consumed and NOT delivered: {}.",
					unit.orderId, unit.unit, unit.total, a_reason);
			};

			if (!player) {
				spdlog::error("AlchemyCraftExecutor::Tick: no PlayerCharacter singleton, cannot grant crafted item.");
				notDelivered("no PlayerCharacter singleton");
				return;
			}

			// Re-resolve the ingredient forms from the ad-hoc Recipe's
			// ItemRefs (- the queue only stores
			// identity, not the original RE::IngredientItem* pointers).
			std::vector<RE::IngredientItem*> ingredientForms;
			for (const auto& ingredient : a_recipe.ingredients) {
				auto* form = RE::TESForm::LookupByID(ingredient.item.formID);
				auto* ingredientForm = form ? form->As<RE::IngredientItem>() : nullptr;
				if (!ingredientForm) {
					spdlog::error("AlchemyCraftExecutor::Tick: could not re-resolve ingredient '{}' at "
								 "production time - unit not produced.",
						ingredient.item.editorID);
					notDelivered("ingredient could not be re-resolved at production time");
					return;
				}
				ingredientForms.push_back(ingredientForm);
			}

			const auto gathered = GatherEffects(ingredientForms);
			const auto perkState = BuildPerkState(player);
			const auto result = Engine::ComputeAlchemyResult(gathered.engineIngredients, gathered.effectMeta, perkState);
			if (!result) {
				spdlog::error("AlchemyCraftExecutor::Tick: no shared effect at production time (unexpected - "
							 "already validated at enqueue) - unit not produced.");
				notDelivered("no shared effect at production time");
				return;
			}

			// this whole Tick is invoked once per frame from inside
			// Core::UIModule::RenderAlchemySection - i.e. from the ImGui
			// render callback, not from the game's own menu/script update
			// loop the way vanilla alchemy crafting runs. Deferring the
			// actual item creation/grant onto SKSE's own task queue (which
			// SKSE guarantees runs outside any render pass) is unconfirmed
			// as a fix for anything specific, but it removes the one
			// concrete difference found between this code path and
			// vanilla's - see. Everything captured here is
			// copied by value (Engine::AlchemyResult, IngredientItem* forms
			// are stable loaded-form pointers) so the deferred task has no
			// dependency on this frame's local state.
			spdlog::info("AlchemyCraftExecutor: order {} unit {} of {}: delivery task scheduled ({} effect(s), {}).",
				unit.orderId, unit.unit, unit.total, result->effects.size(), result->isPoison ? "poison" : "potion");
			SKSE::GetTaskInterface()->AddTask([this, unit, notDelivered, result = *result, ingredientForms]() {
				auto* deferredPlayer = RE::PlayerCharacter::GetSingleton();
				if (!deferredPlayer) {
					spdlog::error("AlchemyCraftExecutor::Tick: no PlayerCharacter singleton at delivery time, "
								 "cannot grant crafted item.");
					notDelivered("no PlayerCharacter singleton at delivery time");
					return;
				}

				// see the matching comment in Craft above.
				RE::CreatedObjPtr<RE::AlchemyItem> potionHolder;
				RE::CreatedObjPtr<RE::AlchemyItem> poisonHolder;
				spdlog::info("AlchemyCraftExecutor: delivery step 1: creating the {}.", result.isPoison ? "poison" : "potion");
				auto* createdItem = CreatePotionOrPoison(result, potionHolder, poisonHolder);
				if (!createdItem) {
					notDelivered("the potion/poison could not be created");
					return;
				}
				spdlog::info("AlchemyCraftExecutor: delivery step 2: created item {:#x} (form {:#010x}); adding to player.",
					reinterpret_cast<std::uintptr_t>(createdItem), createdItem->GetFormID());

				const auto countBefore = deferredPlayer->GetItemCount(createdItem);
				deferredPlayer->AddObjectToContainer(createdItem, nullptr, 1, nullptr);
				spdlog::info("AlchemyCraftExecutor: delivery step 3: AddObjectToContainer returned.");
				// AddObjectToContainer is silent; show the vanilla "added to
				// inventory" HUD message and sound.
				RE::SendHUDMessage::ShowInventoryChangeMessage(createdItem, 1, /*a_added=*/true, /*a_playSound=*/true);
				spdlog::info("AlchemyCraftExecutor: delivery step 4: HUD message shown.");
				const auto createdFormID = createdItem->GetFormID();
				LogCreatedRefCount("M2 after add to player", createdFormID, result.isPoison);
				const auto countAfter = deferredPlayer->GetItemCount(createdItem);
				if (countAfter <= countBefore) {
					notDelivered("AddObjectToContainer did not raise the player's count of the created item");
				}
				// the direct deferredPlayer->GetActorValue crashed on 1.6.1170 (compiler-baked
					// subobject offset 0x98, real one 0xB0/0xB8); go through AsActorValueOwner as says.
					const auto* alchemyOwner = deferredPlayer->AsActorValueOwner();
					const float alchemySkillNow =
						alchemyOwner ? alchemyOwner->GetActorValue(RE::ActorValue::kAlchemy) : -1.0f;
					spdlog::info("AlchemyCraftExecutor: order {} unit {} of {} delivered:{:#010x} '{}' ({}), player "
							 "count {} -> {}, gold value {}, Alchemy skill {:.1f}.",
					unit.orderId, unit.unit, unit.total, createdItem->GetFormID(), createdItem->GetName(),
					result.isPoison ? "poison" : "potion", countBefore, countAfter, createdItem->GetGoldValue(),
					alchemySkillNow);
				LearnIngredientEffects(ingredientForms, result);
				GrantAlchemyXp(deferredPlayer, createdItem);
				// keep the manager reference for the session instead of
				// releasing it (M3 is logged inside RetainDelivered).
				RetainDelivered(result.isPoison ? std::move(poisonHolder) : std::move(potionHolder), result.isPoison);
			});
		};

		const auto outcome = m_queue.Tick(a_deltaSeconds, availability, consume, produce);

		if (m_unitsThisTick > 0) {
			spdlog::info("AlchemyCraftExecutor::Tick: processed {} unit(s) in this Tick (deltaTime {:.4f}s).",
				m_unitsThisTick, a_deltaSeconds);
		}
		if (outcome.blockedByMaterials != m_wasBlocked) {
			m_wasBlocked = outcome.blockedByMaterials;
			if (!m_queue.IsEmpty()) {
				const auto& front = m_queue.Orders().front();
				spdlog::info("AlchemyCraftExecutor::Tick: order {} {} ({}/{} done).", front.id,
					m_wasBlocked ? "BLOCKED by missing materials" : "unblocked", front.quantityCompleted,
					front.quantityRequested);
			}
		}
		if (outcome.orderCompleted) {
			spdlog::info("AlchemyCraftExecutor::Tick: an order finished all its units{}.",
				outcome.queueDrained ? "; the queue is now empty" : "");
		}

		m_pendingAtLastTick = !m_queue.IsEmpty();
		if (m_pendingAtLastTick) {
			const auto& front = m_queue.Orders().front();
			m_watchOrderId = front.id;
			m_watchCompleted = front.quantityCompleted;
			m_watchRequested = front.quantityRequested;
		}
	}
}
