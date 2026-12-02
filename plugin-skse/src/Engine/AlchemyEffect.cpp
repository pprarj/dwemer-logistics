// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure potion/poison effect calculation. Formula reference:
// https://en.uesp.net/wiki/Skyrim:Alchemy_Effects
// Purity, Seeker of Shadows and non-standard ingredient multipliers are not modeled.
// Potion-versus-poison selection uses pre-perk effect value.

#include "AlchemyEffect.h"

#include <algorithm>
#include <cmath>

namespace DwemerLogistics::Engine
{
	namespace
	{
		// GetGameSetting fAlchemyIngredientInitMult / fAlchemySkillFactor,
		// per the UESP PowerFactor pseudocode.
		constexpr float kIngredientInitMult = 4.0f;
		constexpr float kSkillFactor = 1.5f;

		// PowerFactor(effect), UESP pseudocode:
		// ingredientMult * (1 + (skillFactor - 1) * alchemySkill / 100) *
		// (1 + fortifyAlchemy/100) * (1 + alchemistPerk/100) *
		// (1 + physicianPerk/100) * (1 + benefactorPerk/100 + poisonerPerk/100)
		// a_isPoison decides which of benefactor/poisoner can be non-zero -
		// only one is ever active for a given craft (UESP: "Only one of
		// Benefactor_Perk or Poisoner_Perk is ever non-zero").
		float ComputePowerFactor(const AlchemyEffectMeta& a_meta, const AlchemyPerkState& a_perk, bool a_isPoison)
		{
			const float physicianBonus = (a_perk.hasPhysicianPerk && a_meta.boostedByPhysician) ? 25.0f : 0.0f;
			const float benefactorBonus = (!a_isPoison && a_perk.hasBenefactorPerk && a_meta.isBeneficial) ? 25.0f : 0.0f;
			const float poisonerBonus = (a_isPoison && a_perk.hasPoisonerPerk && a_meta.isHarmful) ? 25.0f : 0.0f;

			return kIngredientInitMult *
				   (1.0f + (kSkillFactor - 1.0f) * a_perk.alchemySkill / 100.0f) *
				   (1.0f + a_perk.fortifyAlchemyPercent / 100.0f) *
				   (1.0f + static_cast<float>(a_perk.alchemistPerkPercent) / 100.0f) *
				   (1.0f + physicianBonus / 100.0f) *
				   (1.0f + benefactorBonus / 100.0f + poisonerBonus / 100.0f);
		}

		struct Candidate
		{
			std::uint32_t count = 0;
			const IngredientEffectEntry* strongest = nullptr;  // highest EFIT cost - UESP "Non-Standard Ingredients"
		};

		// magnitude/duration for one effect, given the strongest contributing
		// ingredient entry and a power factor - the shared middle of the UESP
		// "magnitude, duration, and gold value" pseudocode (the value/gold
		// part is intentionally not computed here, see header comment).
		void ApplyMagnitudeAndDuration(const AlchemyEffectMeta& a_meta, const IngredientEffectEntry& a_strongest,
			float a_powerFactor, float& a_outMagnitude, float& a_outDuration)
		{
			a_outMagnitude = a_meta.noMagnitude ? 0.0f : a_strongest.magnitude;
			if (a_meta.powerAffectsMagnitude) {
				a_outMagnitude = std::round(a_outMagnitude * a_powerFactor);
			}

			a_outDuration = a_meta.noDuration ? 0.0f : static_cast<float>(a_strongest.duration);
			if (a_meta.powerAffectsDuration) {
				a_outDuration = std::round(a_outDuration * a_powerFactor);
			}
		}
	}

	std::optional<AlchemyResult> ComputeAlchemyResult(
		const std::vector<AlchemyIngredient>& a_ingredients,
		const std::unordered_map<std::uint32_t, AlchemyEffectMeta>& a_effectMeta,
		const AlchemyPerkState& a_perkState)
	{
		std::unordered_map<std::uint32_t, Candidate> candidates;
		for (const auto& ingredient : a_ingredients) {
			for (const auto& entry : ingredient.effects) {
				auto& candidate = candidates[entry.effectFormID];
				++candidate.count;
				if (!candidate.strongest || entry.cost > candidate.strongest->cost) {
					candidate.strongest = &entry;
				}
			}
		}

		std::vector<std::pair<std::uint32_t, const IngredientEffectEntry*>> surviving;
		for (const auto& [formID, candidate] : candidates) {
			if (candidate.count >= 2 && a_effectMeta.contains(formID)) {
				surviving.emplace_back(formID, candidate.strongest);
			}
		}

		if (surviving.empty()) {
			return std::nullopt;
		}

		// Potion-vs-poison is decided by the effect with the largest raw gold
		// cost, computed WITHOUT perk bonuses (UESP: "The determination of
		// the strongest effect is actually done before the perks are
		// factored into the gold cost").
		AlchemyPerkState skillOnly;
		skillOnly.alchemySkill = a_perkState.alchemySkill;

		bool isPoison = false;
		float bestRawCost = -1.0f;
		for (const auto& [formID, strongest] : surviving) {
			const auto& meta = a_effectMeta.at(formID);
			const float rawPowerFactor = ComputePowerFactor(meta, skillOnly, false);

			float magnitude = 0.0f;
			float duration = 0.0f;
			ApplyMagnitudeAndDuration(meta, *strongest, rawPowerFactor, magnitude, duration);

			const float magnitudeFactor = magnitude > 0.0f ? magnitude : 1.0f;
			const float durationFactor = duration > 0.0f ? duration / 10.0f : 1.0f;
			const float rawCost = meta.baseCost * std::pow(magnitudeFactor * durationFactor, 1.1f);

			if (rawCost > bestRawCost) {
				bestRawCost = rawCost;
				isPoison = meta.isHarmful;
			}
		}

		AlchemyResult result;
		result.isPoison = isPoison;
		result.effects.reserve(surviving.size());

		for (const auto& [formID, strongest] : surviving) {
			const auto& meta = a_effectMeta.at(formID);
			const float powerFactor = ComputePowerFactor(meta, a_perkState, isPoison);

			float magnitude = 0.0f;
			float duration = 0.0f;
			ApplyMagnitudeAndDuration(meta, *strongest, powerFactor, magnitude, duration);

			AlchemyResultEffect resultEffect;
			resultEffect.effectFormID = formID;
			resultEffect.magnitude = magnitude;
			resultEffect.duration = static_cast<std::uint32_t>(std::max(0.0f, duration));
			resultEffect.cost = meta.baseCost;
			result.effects.push_back(resultEffect);
		}

		return result;
	}
}
