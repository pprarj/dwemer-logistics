// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for craftability.

#include "TestFramework.h"

#include "Engine/Craftability.h"

using namespace DwemerLogistics::Engine;

namespace
{
	ItemRef MakeItem(const char* editorID)
	{
		ItemRef item;
		item.editorID = editorID;
		item.pluginName = "Skyrim.esm";
		return item;
	}

	InventorySource Player() { return InventorySource{ 0, true, 0.0f }; }
	InventorySource Container(std::uint32_t formID, float distance) { return InventorySource{ formID, false, distance }; }

	Recipe MakeRecipe(std::vector<RecipeIngredient> ingredients)
	{
		Recipe recipe;
		recipe.sourceFormID = 0x1000;
		recipe.resultItem = MakeItem("IronDagger");
		recipe.resultCount = 1;
		recipe.ingredients = std::move(ingredients);
		recipe.conditionsPassed = true;
		return recipe;
	}
}

DL_TEST(Craftability_LimitedByScarcestIngredient)
{
	VirtualInventory inv;
	const auto ingot = MakeItem("IronIngot");
	const auto leather = MakeItem("Leather");
	inv.SetStock(ingot, Player(), 10);
	inv.SetStock(leather, Player(), 3);

	const auto recipe = MakeRecipe({ RecipeIngredient{ ingot, 1 }, RecipeIngredient{ leather, 1 } });

	DL_CHECK_EQ(MaxCraftable(recipe, inv), static_cast<std::uint32_t>(3));
}

DL_TEST(Craftability_SumsAcrossPlayerAndContainers)
{
	VirtualInventory inv;
	const auto ingot = MakeItem("IronIngot");
	inv.SetStock(ingot, Player(), 2);
	inv.SetStock(ingot, Container(0x100, 500.0f), 5);

	const auto recipe = MakeRecipe({ RecipeIngredient{ ingot, 1 } });

	DL_CHECK_EQ(MaxCraftable(recipe, inv), static_cast<std::uint32_t>(7));
}

DL_TEST(Craftability_ZeroWhenIngredientCompletelyMissing)
{
	VirtualInventory inv;
	const auto ingot = MakeItem("IronIngot");
	inv.SetStock(ingot, Player(), 10);

	const auto recipe = MakeRecipe({ RecipeIngredient{ ingot, 1 }, RecipeIngredient{ MakeItem("Leather"), 1 } });

	DL_CHECK_EQ(MaxCraftable(recipe, inv), static_cast<std::uint32_t>(0));
}

DL_TEST(Craftability_DividesByIngredientCountPerUnit)
{
	VirtualInventory inv;
	const auto ingot = MakeItem("IronIngot");
	inv.SetStock(ingot, Player(), 7);

	// 2 ingots per dagger - floor(7 / 2) = 3.
	const auto recipe = MakeRecipe({ RecipeIngredient{ ingot, 2 } });

	DL_CHECK_EQ(MaxCraftable(recipe, inv), static_cast<std::uint32_t>(3));
}

DL_TEST(Craftability_ZeroForRecipeWithNoIngredients)
{
	VirtualInventory inv;
	const auto recipe = MakeRecipe({});

	DL_CHECK_EQ(MaxCraftable(recipe, inv), static_cast<std::uint32_t>(0));
}
