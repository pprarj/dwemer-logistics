// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for alchemy effect.

#include "TestFramework.h"

#include "Engine/AlchemyEffect.h"

using namespace DwemerLogistics::Engine;

namespace
{
	constexpr std::uint32_t kRestoreHealth = 0x100;
	constexpr std::uint32_t kFrostDamage = 0x200;
	constexpr std::uint32_t kFortifyStamina = 0x300;

	std::unordered_map<std::uint32_t, AlchemyEffectMeta> StandardMeta()
	{
		std::unordered_map<std::uint32_t, AlchemyEffectMeta> meta;

		AlchemyEffectMeta restoreHealth;
		restoreHealth.effectFormID = kRestoreHealth;
		restoreHealth.baseCost = 6.0f;
		restoreHealth.powerAffectsMagnitude = true;
		restoreHealth.isBeneficial = true;
		restoreHealth.boostedByPhysician = true;
		meta[kRestoreHealth] = restoreHealth;

		AlchemyEffectMeta frostDamage;
		frostDamage.effectFormID = kFrostDamage;
		frostDamage.baseCost = 8.0f;
		frostDamage.powerAffectsMagnitude = true;
		frostDamage.isHarmful = true;
		meta[kFrostDamage] = frostDamage;

		AlchemyEffectMeta fortifyStamina;
		fortifyStamina.effectFormID = kFortifyStamina;
		fortifyStamina.baseCost = 4.0f;
		fortifyStamina.powerAffectsDuration = true;
		fortifyStamina.isBeneficial = true;
		meta[kFortifyStamina] = fortifyStamina;

		return meta;
	}
}

DL_TEST(Alchemy_NoSharedEffectYieldsNoResult)
{
	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kFrostDamage, 10.0f, 0, 5.0f });

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), AlchemyPerkState{});
	DL_CHECK(!result.has_value());
}

DL_TEST(Alchemy_EffectSharedByTwoIngredientsSurvives)
{
	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });
	a.effects.push_back({ kFrostDamage, 10.0f, 0, 5.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });
	b.effects.push_back({ kFortifyStamina, 5.0f, 60, 3.0f });

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), AlchemyPerkState{});
	DL_CHECK(result.has_value());
	// Only RestoreHealth is shared by both (FrostDamage and FortifyStamina
	// each appear on only one ingredient).
	DL_CHECK_EQ(result->effects.size(), static_cast<std::size_t>(1));
	DL_CHECK_EQ(result->effects[0].effectFormID, kRestoreHealth);
}

DL_TEST(Alchemy_MagnitudeMatchesHandComputedFormulaAtSkill100NoPerks)
{
	// PowerFactor = 4 * (1 + 0.5*100/100) * 1 * 1 * 1 * 1 = 4 * 1.5 = 6
	// magnitude = round(10 * 6) = 60
	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });

	AlchemyPerkState perk;
	perk.alchemySkill = 100.0f;

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), perk);
	DL_CHECK(result.has_value());
	DL_CHECK_NEAR(result->effects[0].magnitude, 60.0, 1e-6);
}

DL_TEST(Alchemy_AlchemistAndFortifyAlchemyStackMultiplicatively)
{
	// PowerFactor = 4 * (1 + 0.5*100/100) * (1 + 50/100) * (1 + 100/100) * 1 * 1
	// = 4 * 1.5 * 1.5 * 2 = 18
	// magnitude = round(10 * 18) = 180
	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });

	AlchemyPerkState perk;
	perk.alchemySkill = 100.0f;
	perk.fortifyAlchemyPercent = 50.0f;
	perk.alchemistPerkPercent = 100;  // rank 5

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), perk);
	DL_CHECK(result.has_value());
	DL_CHECK_NEAR(result->effects[0].magnitude, 180.0, 1e-6);
}

DL_TEST(Alchemy_PhysicianPerkOnlyBoostsRestoreEffects)
{
	// RestoreHealth (boostedByPhysician=true): factor includes +25%.
	// FrostDamage (boostedByPhysician=false): unaffected by Physician.
	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });
	a.effects.push_back({ kFrostDamage, 10.0f, 0, 5.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 10.0f, 0, 5.0f });
	b.effects.push_back({ kFrostDamage, 10.0f, 0, 5.0f });

	AlchemyPerkState perk;
	perk.alchemySkill = 100.0f;
	perk.hasPhysicianPerk = true;

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), perk);
	DL_CHECK(result.has_value());

	float restoreMagnitude = -1.0f, frostMagnitude = -1.0f;
	for (const auto& effect : result->effects) {
		if (effect.effectFormID == kRestoreHealth) restoreMagnitude = effect.magnitude;
		if (effect.effectFormID == kFrostDamage) frostMagnitude = effect.magnitude;
	}
	// RestoreHealth: 4*1.5*1.25 = 7.5 -> round(75) = 75
	DL_CHECK_NEAR(restoreMagnitude, 75.0, 1e-6);
	// FrostDamage: 4*1.5 = 6 -> round(60) = 60 (no physician bonus)
	DL_CHECK_NEAR(frostMagnitude, 60.0, 1e-6);
}

DL_TEST(Alchemy_HarmfulPrimaryEffectMakesResultAPoison)
{
	AlchemyIngredient a;
	a.effects.push_back({ kFrostDamage, 50.0f, 0, 20.0f });  // high cost -> primary
	AlchemyIngredient b;
	b.effects.push_back({ kFrostDamage, 50.0f, 0, 20.0f });

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), AlchemyPerkState{});
	DL_CHECK(result.has_value());
	DL_CHECK(result->isPoison);
}

DL_TEST(Alchemy_BeneficialPrimaryEffectMakesResultAPotionNotPoison)
{
	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 50.0f, 0, 20.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 50.0f, 0, 20.0f });

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), AlchemyPerkState{});
	DL_CHECK(result.has_value());
	DL_CHECK(!result->isPoison);
}

DL_TEST(Alchemy_BenefactorAndPoisonerPerksAreMutuallyExclusivePerCraft)
{
	// A potion (beneficial primary effect): Benefactor perk should apply,
	// Poisoner should not, even though the player has both perks.
	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 10.0f, 0, 20.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 10.0f, 0, 20.0f });

	AlchemyPerkState perk;
	perk.alchemySkill = 0.0f;  // isolate the perk bonus from skill scaling
	perk.hasBenefactorPerk = true;
	perk.hasPoisonerPerk = true;

	auto result = ComputeAlchemyResult({ a, b }, StandardMeta(), perk);
	DL_CHECK(result.has_value());
	DL_CHECK(!result->isPoison);
	// PowerFactor = 4 * 1 * 1 * 1 * 1 * (1 + 25/100 + 0) = 5 -> magnitude = round(10*5) = 50
	DL_CHECK_NEAR(result->effects[0].magnitude, 50.0, 1e-6);
}

DL_TEST(Alchemy_StrongestIngredientByEfitCostWinsBaseValues)
{
	// Two ingredients share RestoreHealth but with different base magnitude
	// and EFIT cost - the higher-cost entry's magnitude must be used, per
	// UESP's "Non-Standard Ingredients" priority rule.
	AlchemyIngredient weak;
	weak.effects.push_back({ kRestoreHealth, 10.0f, 0, /*cost*/ 1.0f });
	AlchemyIngredient strong;
	strong.effects.push_back({ kRestoreHealth, 999.0f, 0, /*cost*/ 100.0f });

	auto result = ComputeAlchemyResult({ weak, strong }, StandardMeta(), AlchemyPerkState{});
	DL_CHECK(result.has_value());
	// PowerFactor at skill 0, no perks = 4 -> magnitude = round(999*4) = 3996
	DL_CHECK_NEAR(result->effects[0].magnitude, 3996.0, 1e-6);
}

DL_TEST(Alchemy_NoMagnitudeFlagZeroesMagnitudeRegardlessOfBaseValue)
{
	auto meta = StandardMeta();
	meta[kRestoreHealth].noMagnitude = true;

	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 500.0f, 0, 5.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 500.0f, 0, 5.0f });

	auto result = ComputeAlchemyResult({ a, b }, meta, AlchemyPerkState{});
	DL_CHECK(result.has_value());
	DL_CHECK_NEAR(result->effects[0].magnitude, 0.0, 1e-6);
}

DL_TEST(Alchemy_EffectWithoutPowerAffectsMagnitudeIgnoresSkillAndPerks)
{
	auto meta = StandardMeta();
	meta[kRestoreHealth].powerAffectsMagnitude = false;

	AlchemyIngredient a;
	a.effects.push_back({ kRestoreHealth, 42.0f, 0, 5.0f });
	AlchemyIngredient b;
	b.effects.push_back({ kRestoreHealth, 42.0f, 0, 5.0f });

	AlchemyPerkState perk;
	perk.alchemySkill = 100.0f;
	perk.alchemistPerkPercent = 100;

	auto result = ComputeAlchemyResult({ a, b }, meta, perk);
	DL_CHECK(result.has_value());
	DL_CHECK_NEAR(result->effects[0].magnitude, 42.0, 1e-6);
}
