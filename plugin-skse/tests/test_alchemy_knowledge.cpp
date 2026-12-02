// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for alchemy knowledge.

#include "TestFramework.h"

#include "Engine/AlchemyKnowledge.h"

using namespace DwemerLogistics::Engine;

namespace
{
	ItemRef MakeItem(std::uint32_t formID, const char* editorID)
	{
		ItemRef item;
		item.formID = formID;
		item.editorID = editorID;
		item.pluginName = "Skyrim.esm";
		return item;
	}

	InventorySource Player() { return InventorySource{ 0, true, 0.0f }; }

	constexpr std::uint32_t kRestoreHealth = 0x1001;
	constexpr std::uint32_t kDamageHealth = 0x1002;
	constexpr std::uint32_t kFortifyHealth = 0x1003;
}

DL_TEST(AlchemyKnowledge_GroupsIngredientsSharingAnEffect)
{
	VirtualInventory inv;
	const auto blueMountainFlower = MakeItem(0x10, "BlueMountainFlower");
	const auto blisterwort = MakeItem(0x11, "Blisterwort");
	inv.SetStock(blueMountainFlower, Player(), 1);
	inv.SetStock(blisterwort, Player(), 1);

	std::vector<AlchemyIngredientKnowledge> knowledge;
	knowledge.push_back({ blueMountainFlower, { kRestoreHealth, kFortifyHealth } });
	knowledge.push_back({ blisterwort, { kRestoreHealth, kDamageHealth } });

	const auto groups = GroupIngredientsByEffect(knowledge, inv);

	DL_CHECK_EQ(groups.size(), static_cast<std::size_t>(1));
	DL_CHECK_EQ(groups[0].effectFormID, kRestoreHealth);
	DL_CHECK_EQ(groups[0].ingredients.size(), static_cast<std::size_t>(2));
}

DL_TEST(AlchemyKnowledge_ExcludesEffectsSharedByOnlyOneIngredient)
{
	VirtualInventory inv;
	const auto ingredient = MakeItem(0x10, "Solo");
	inv.SetStock(ingredient, Player(), 1);

	std::vector<AlchemyIngredientKnowledge> knowledge;
	knowledge.push_back({ ingredient, { kRestoreHealth } });

	const auto groups = GroupIngredientsByEffect(knowledge, inv);

	DL_CHECK(groups.empty());
}

DL_TEST(AlchemyKnowledge_IgnoresIngredientsNotAvailableInTheVirtualInventory)
{
	VirtualInventory inv;
	const auto available = MakeItem(0x10, "Available");
	const auto missing = MakeItem(0x11, "Missing");
	inv.SetStock(available, Player(), 1);
	// `missing` is never added to inv - Available returns 0 for it.

	std::vector<AlchemyIngredientKnowledge> knowledge;
	knowledge.push_back({ available, { kRestoreHealth } });
	knowledge.push_back({ missing, { kRestoreHealth } });

	const auto groups = GroupIngredientsByEffect(knowledge, inv);

	DL_CHECK(groups.empty());  // only 1 AVAILABLE ingredient carries the effect
}

DL_TEST(AlchemyKnowledge_ReturnsMultipleGroupsSortedByEffectFormId)
{
	VirtualInventory inv;
	const auto a = MakeItem(0x10, "A");
	const auto b = MakeItem(0x11, "B");
	const auto c = MakeItem(0x12, "C");
	inv.SetStock(a, Player(), 1);
	inv.SetStock(b, Player(), 1);
	inv.SetStock(c, Player(), 1);

	std::vector<AlchemyIngredientKnowledge> knowledge;
	knowledge.push_back({ a, { kDamageHealth, kFortifyHealth } });
	knowledge.push_back({ b, { kDamageHealth } });
	knowledge.push_back({ c, { kFortifyHealth } });

	const auto groups = GroupIngredientsByEffect(knowledge, inv);

	DL_CHECK_EQ(groups.size(), static_cast<std::size_t>(2));
	DL_CHECK_EQ(groups[0].effectFormID, kDamageHealth);    // 0x1002 < 0x1003
	DL_CHECK_EQ(groups[1].effectFormID, kFortifyHealth);
}

DL_TEST(AlchemyKnowledge_IngredientsWithinAGroupAreSortedByFormId)
{
	VirtualInventory inv;
	const auto higher = MakeItem(0x99, "Higher");
	const auto lower = MakeItem(0x10, "Lower");
	inv.SetStock(higher, Player(), 1);
	inv.SetStock(lower, Player(), 1);

	std::vector<AlchemyIngredientKnowledge> knowledge;
	knowledge.push_back({ higher, { kRestoreHealth } });
	knowledge.push_back({ lower, { kRestoreHealth } });

	const auto groups = GroupIngredientsByEffect(knowledge, inv);

	DL_CHECK_EQ(groups.size(), static_cast<std::size_t>(1));
	DL_CHECK_EQ(groups[0].ingredients[0].formID, static_cast<std::uint32_t>(0x10));
	DL_CHECK_EQ(groups[0].ingredients[1].formID, static_cast<std::uint32_t>(0x99));
}
