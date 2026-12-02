// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Game-thread alchemy execution and FIFO queue over the virtual inventory.
// Retain created-object manager references until revert to keep delivered forms alive.
// Potion and poison holders use the manager policy; never trust AddPoison return layout.

#pragma once

#include "Engine/AlchemyEffect.h"
#include "Engine/CraftQueue.h"
#include "Engine/VirtualInventory.h"

#include "RE/B/BGSCreatedObjectManager.h"
#include "RE/B/BSTEvent.h"

#include <atomic>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace RE
{
	class TESForm;
	class EffectSetting;
	class BGSPerk;
	class PlayerCharacter;
	class IngredientItem;
	class AlchemyItem;
	class MenuOpenCloseEvent;
}

namespace DwemerLogistics::EngineBound
{
	// Also a MenuOpenCloseEvent sink, for logging only : a
	// menu change while an order is pending is one of the ways the queue stops
	// ticking, and nothing else records that moment.
	class AlchemyCraftExecutor : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(
			const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>* a_eventSource) override;

		// Missing perk forms are treated as not unlocked and reported in the log.
		void Initialize(double a_secondsPerUnit = 0.35);

		// The immediate craft entry point remains available; the panel enqueues instead.
		bool Craft(const std::vector<RE::TESForm*>& a_selectedIngredients, Engine::VirtualInventory& a_virtualInventory);

		// the panel's "Add to queue" entry point.
		// a_selectedIngredients: same 2-4 distinct RE::IngredientItem forms
		// rule as Craft. Returns std::nullopt (nothing enqueued) if the
		// count is not 2-4, a form is not an ingredient, or no effect is
		// shared by 2+ of them - this last check uses a neutral (zeroed)
		// perk state deliberately: whether some effect is shared at all is
		// a static property of the ingredient records themselves, never
		// affected by player perks/skill (see AlchemyEffect.cpp - only
		// magnitude/duration depend on perk state, never the "candidate.
		// count >= 2" existence check), so it is safe to validate once here
		// rather than re-validating (and potentially rejecting mid-queue)
		// every unit. Does NOT check current stock - same as
		// CraftExecutor::Enqueue for Module A, the panel is responsible for
		// only offering this when Engine::MaxCraftable-equivalent math says
		// stock exists (UIModule.cpp builds a throwaway Engine::Recipe for
		// exactly this, reusing Engine::MaxCraftable unchanged).
		std::optional<std::size_t> EnqueueCraft(
			const std::vector<RE::TESForm*>& a_selectedIngredients, std::uint32_t a_quantity);

		bool Cancel(std::size_t a_orderId);
		void Pause();
		void Resume();
		bool IsEmpty() const;

		// Applies a config change live (settings page) -
		// affects units not yet produced, never loses in-flight progress.
		// Same call site as CraftExecutor::SetSecondsPerUnit
		// (Core::UIModule::RenderSettingsSection).
		void SetSecondsPerUnit(double a_secondsPerUnit);

		const Engine::CraftQueue& Queue() const;

		// Advances production by a_deltaSeconds, drawing materials from
		// a_virtualInventory (player first, then containers by ascending
		// distance -), exactly like
		// EngineBound::CraftExecutor::Tick. Recomputes the potion/poison
		// for each unit produced (perk state can drift between enqueue and
		// production - same rule the single-shot Craft above always
		// followed) and grants it to the player. The caller is responsible
		// for only calling this while the alchemy panel tab is actually
		// being viewed (Core::UIModule::RenderAlchemySection), same "sem
		// producao offline" rule as Module A.
		void Tick(double a_deltaSeconds, Engine::VirtualInventory& a_virtualInventory);

		// set when Tick found the virtual inventory claiming more of an
		// ingredient than the real source holds (a stale snapshot). Returns the
		// flag and clears it; the caller rebuilds the snapshot when it is true.
		// every potion/poison this executor delivers keeps one
		// BGSCreatedObjectManager reference for the whole session, so the
		// manager cannot tear the item down while it sits in an inventory.
		// Takes over the holder (same-type move, no Release).
		void RetainDelivered(RE::CreatedObjPtr<RE::AlchemyItem>&& a_holder, bool a_isPoison);

		// marker M4: logs refCount and table presence of every retained item.
		void AuditRetained(const char* a_tag) const;

		// a revert (load/new game) rebuilds the manager's tables, so the
		// retained pointers are stale. They are abandoned WITHOUT a DecrementRef
		// (the vector is moved to the heap and never destroyed).
		void AbandonRetained();

		bool ConsumeRebuildRequest()
		{
			const bool requested = m_rebuildRequested;
			m_rebuildRequested = false;
			return requested;
		}

	private:
		struct EffectGatherResult
		{
			std::vector<Engine::AlchemyIngredient> engineIngredients;
			std::unordered_map<std::uint32_t, Engine::AlchemyEffectMeta> effectMeta;
		};

		Engine::AlchemyEffectMeta BuildEffectMeta(RE::EffectSetting* a_effect) const;
		Engine::AlchemyPerkState BuildPerkState(RE::PlayerCharacter* a_player) const;

		// Shared by Craft, EnqueueCraft (validation only) and Tick's
		// produce callback - reads each ingredient's RE::Effect list into
		// the engine-agnostic shape Engine::ComputeAlchemyResult needs.
		EffectGatherResult GatherEffects(const std::vector<RE::IngredientItem*>& a_ingredientForms) const;

		// Shared by Craft and Tick's produce callback - turns an
		// already-computed Engine::AlchemyResult into a real interned
		// RE::AlchemyItem via BGSCreatedObjectManager::AddPotion/AddPoison.
		// Returns nullptr (logged) if the manager singleton is unavailable
		// or does not return an item.
		// a_potionHolder: for the potion branch, AddPotion's out-param IS the
		// only reference keeping BGSCreatedObjectManager from tearing the
		// dynamic AlchemyItem back down (- a Nexus crash
		// report traced to this). The caller must keep it alive across the
		// whole use of the returned pointer, including the
		// AddObjectToContainer call - do not let it go out of scope inside
		// this function.
		RE::AlchemyItem* CreatePotionOrPoison(
			const Engine::AlchemyResult& a_result, RE::CreatedObjPtr<RE::AlchemyItem>& a_potionHolder,
			RE::CreatedObjPtr<RE::AlchemyItem>& a_poisonHolder) const;
		// a_poisonHolder: AddPoison's out-param. The poison pointer comes from
		// it, never from AddPoison's return value. It uses
		// the manager's ref policy like the potion holder : the header's
		// default-policy type ends in delete when DecRef returns 0.

		// Successfully combining ingredients reveals their shared effects to the player.
		void LearnIngredientEffects(
			const std::vector<RE::IngredientItem*>& a_ingredientForms, const Engine::AlchemyResult& a_result) const;

		// Which unit of which order the queue is working on right now. Only
		// valid inside Engine::CraftQueue's consume/produce callbacks (the
		// order is still at the front of the queue there).
		struct UnitContext
		{
			std::size_t orderId = 0;
			std::uint32_t unit = 0;   // 1-based, "k" of "k of N"
			std::uint32_t total = 0;  // "N"
		};
		UnitContext CurrentUnit() const;

		Engine::CraftQueue m_queue;

		struct RetainedItem
		{
			RE::CreatedObjPtr<RE::AlchemyItem> holder;
			std::uint32_t formID = 0;
			bool isPoison = false;
		};
		std::vector<RetainedItem> m_retained;  // only touched on the game thread

		// Tick-continuity bookkeeping, log only. Written by Tick, read
		// by the menu sink.
		std::atomic<long long> m_lastTickMs{ 0 };
		bool m_pendingAtLastTick = false;
		bool m_wasBlocked = false;
		bool m_rebuildRequested = false;
		std::size_t m_watchOrderId = 0;
		std::uint32_t m_watchCompleted = 0;
		std::uint32_t m_watchRequested = 0;
		std::uint32_t m_unitsThisTick = 0;

		RE::BGSPerk* m_alchemistRanks[5] = {};
		RE::BGSPerk* m_physicianPerk = nullptr;
		RE::BGSPerk* m_benefactorPerk = nullptr;
		RE::BGSPerk* m_poisonerPerk = nullptr;
	};
}
