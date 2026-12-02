// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for virtual inventory.

#include "TestFramework.h"

#include "Engine/VirtualInventory.h"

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
	InventorySource Container(std::uint32_t formID, float distance)
	{
		return InventorySource{ formID, false, distance };
	}
}

DL_TEST(VirtualInventory_AvailableSumsAcrossAllSources)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");

	inv.SetStock(ingot, Player(), 2);
	inv.SetStock(ingot, Container(0x100, 500.0f), 3);
	inv.SetStock(ingot, Container(0x200, 1000.0f), 5);

	DL_CHECK_EQ(inv.Available(ingot), static_cast<std::uint32_t>(10));
}

DL_TEST(VirtualInventory_PlanReturnsNulloptWhenNotEnoughTotal)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");
	inv.SetStock(ingot, Player(), 1);

	const auto plan = inv.PlanConsumption(ingot, 5);
	DL_CHECK(!plan.has_value());
}

DL_TEST(VirtualInventory_PlanDrawsFromPlayerBeforeContainers)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");

	inv.SetStock(ingot, Player(), 2);
	inv.SetStock(ingot, Container(0x100, 100.0f), 10);

	const auto plan = inv.PlanConsumption(ingot, 3);
	DL_CHECK(plan.has_value());
	DL_CHECK_EQ(plan->size(), static_cast<std::size_t>(2));
	DL_CHECK(plan->at(0).source.isPlayer);
	DL_CHECK_EQ(plan->at(0).count, static_cast<std::uint32_t>(2));
	DL_CHECK(!plan->at(1).source.isPlayer);
	DL_CHECK_EQ(plan->at(1).count, static_cast<std::uint32_t>(1));
}

DL_TEST(VirtualInventory_PlanOrdersContainersByAscendingDistance)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");

	// Registered out of distance order on purpose.
	inv.SetStock(ingot, Container(0x300, 900.0f), 5);
	inv.SetStock(ingot, Container(0x100, 100.0f), 5);
	inv.SetStock(ingot, Container(0x200, 500.0f), 5);

	const auto plan = inv.PlanConsumption(ingot, 12);
	DL_CHECK(plan.has_value());
	DL_CHECK_EQ(plan->size(), static_cast<std::size_t>(3));
	DL_CHECK_EQ(plan->at(0).source.sourceFormID, static_cast<std::uint32_t>(0x100));
	DL_CHECK_EQ(plan->at(1).source.sourceFormID, static_cast<std::uint32_t>(0x200));
	DL_CHECK_EQ(plan->at(2).source.sourceFormID, static_cast<std::uint32_t>(0x300));
}

DL_TEST(VirtualInventory_PlanStopsAsSoonAsNeededCountIsSatisfied)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");

	inv.SetStock(ingot, Player(), 10);
	inv.SetStock(ingot, Container(0x100, 100.0f), 10);

	const auto plan = inv.PlanConsumption(ingot, 4);
	DL_CHECK(plan.has_value());
	DL_CHECK_EQ(plan->size(), static_cast<std::size_t>(1));  // player alone covers it
	DL_CHECK_EQ(plan->at(0).count, static_cast<std::uint32_t>(4));
}

DL_TEST(VirtualInventory_ApplyConsumptionDecrementsMatchingEntries)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");

	inv.SetStock(ingot, Player(), 2);
	inv.SetStock(ingot, Container(0x100, 100.0f), 5);

	const auto plan = inv.PlanConsumption(ingot, 4);
	DL_CHECK(plan.has_value());

	inv.ApplyConsumption(ingot, *plan);

	DL_CHECK_EQ(inv.Available(ingot), static_cast<std::uint32_t>(3));  // 7 - 4
}

DL_TEST(VirtualInventory_SetStockReplacesRatherThanAccumulates)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");

	inv.SetStock(ingot, Player(), 5);
	inv.SetStock(ingot, Player(), 8);  // rebuilding the snapshot, not adding to it

	DL_CHECK_EQ(inv.Available(ingot), static_cast<std::uint32_t>(8));
}

DL_TEST(VirtualInventory_KnownItemsListsEachDistinctItemOnce)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");
	const ItemRef flower = MakeItem("BlueMountainFlower");

	inv.SetStock(ingot, Player(), 2);
	inv.SetStock(ingot, Container(0x100, 500.0f), 3);  // same item, second source
	inv.SetStock(flower, Player(), 1);

	const auto known = inv.KnownItems();
	DL_CHECK_EQ(known.size(), static_cast<std::size_t>(2));
}

DL_TEST(VirtualInventory_KnownItemsExcludesZeroCountEntries)
{
	VirtualInventory inv;
	const ItemRef ingot = MakeItem("IronIngot");

	inv.SetStock(ingot, Player(), 0);

	DL_CHECK(inv.KnownItems().empty());
}
