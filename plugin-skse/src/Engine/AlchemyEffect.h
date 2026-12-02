// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure potion/poison effect calculation. Formula reference:
// https://en.uesp.net/wiki/Skyrim:Alchemy_Effects
// Purity, Seeker of Shadows and non-standard ingredient multipliers are not modeled.
// Potion-versus-poison selection uses pre-perk effect value.

#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace DwemerLogistics::Engine
{
	// Static data about one distinct magic effect (MGEF), gathered once by
	// EngineBound from RE::EffectSetting - never changes per-craft.
	struct AlchemyEffectMeta
	{
		std::uint32_t effectFormID = 0;
		float baseCost = 0.0f;
		bool noMagnitude = false;
		bool noDuration = false;
		bool powerAffectsMagnitude = false;
		bool powerAffectsDuration = false;
		bool isBeneficial = false;   // has the MagicAlchBeneficial keyword
		bool isHarmful = false;      // has the MagicAlchHarmful keyword
		bool boostedByPhysician = false;  // Restore Health/Magicka/Stamina
	};

	// One ingredient's raw EFIT entry for one of its (up to 4) effects.
	struct IngredientEffectEntry
	{
		std::uint32_t effectFormID = 0;
		float magnitude = 0.0f;
		std::uint32_t duration = 0;
		float cost = 0.0f;  // EFIT cost - decides the "strongest ingredient" per the design's Non-Standard Ingredients rule
	};

	struct AlchemyIngredient
	{
		std::vector<IngredientEffectEntry> effects;
	};

	// Player-side inputs. alchemistPerkPercent is already resolved to
	// 0/20/40/60/80/100 by EngineBound (checking perk ranks highest-first).
	struct AlchemyPerkState
	{
		float alchemySkill = 0.0f;
		float fortifyAlchemyPercent = 0.0f;
		std::uint32_t alchemistPerkPercent = 0;
		bool hasPhysicianPerk = false;
		bool hasBenefactorPerk = false;
		bool hasPoisonerPerk = false;
	};

	struct AlchemyResultEffect
	{
		std::uint32_t effectFormID = 0;
		float magnitude = 0.0f;
		std::uint32_t duration = 0;
		float cost = 0.0f;
	};

	struct AlchemyResult
	{
		std::vector<AlchemyResultEffect> effects;
		bool isPoison = false;
	};

	// nullopt when no effect is shared by 2+ ingredients (nothing to craft -
	// matches vanilla: selecting ingredients with no common effect produces
	// no result).
	std::optional<AlchemyResult> ComputeAlchemyResult(
		const std::vector<AlchemyIngredient>& a_ingredients,
		const std::unordered_map<std::uint32_t, AlchemyEffectMeta>& a_effectMeta,
		const AlchemyPerkState& a_perkState);
}
