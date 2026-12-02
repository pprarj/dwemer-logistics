// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for craft queue.

#include "TestFramework.h"

#include "Engine/CraftQueue.h"

#include <map>
#include <string>

using namespace DwemerLogistics::Engine;

namespace
{
	ItemRef MakeItem(const char* editorID)
	{
		ItemRef item;
		item.editorID = editorID;
		item.pluginName = "Skyrim.esm";
		// formID intentionally left at 0: exercises the editorID+pluginName
		// fallback identity path used by tests (formID resolution is an
		// EngineBound concern, out of scope for pure-logic tests).
		return item;
	}

	Recipe MakeIronDaggerRecipe()
	{
		Recipe recipe;
		recipe.sourceFormID = 0x0001397D;  // ASSUMPTION: illustrative only, not persisted.
		recipe.resultItem = MakeItem("IronDagger");
		recipe.resultCount = 1;
		recipe.benchKeyword = "CraftingSmithingForge";
		recipe.conditionsPassed = true;
		recipe.ingredients.push_back({ MakeItem("IronIngot"), 1 });
		recipe.ingredients.push_back({ MakeItem("Leather"), 1 });
		return recipe;
	}

	// Simple in-memory stock used as the availability/consume callbacks so
	// tests read like a tiny fake virtual inventory.
	struct FakeStock
	{
		std::map<std::string, std::uint32_t> counts;

		std::uint32_t Query(const ItemRef& item) const
		{
			const auto it = counts.find(item.editorID);
			return it == counts.end() ? 0 : it->second;
		}

		void Take(const ItemRef& item, std::uint32_t count)
		{
			counts[item.editorID] -= count;
		}
	};
}

DL_TEST(ItemRef_IdentityFallsBackToEditorIdAndPlugin)
{
	ItemRef a = MakeItem("IronIngot");
	ItemRef b = MakeItem("IronIngot");
	ItemRef c = MakeItem("Leather");

	DL_CHECK(a == b);
	DL_CHECK(a != c);
}

DL_TEST(ItemRef_ResolvedFormIdWinsOverEditorId)
{
	ItemRef a;
	a.formID = 0x123;
	a.editorID = "Foo";
	ItemRef b;
	b.formID = 0x123;
	b.editorID = "Bar";  // deliberately mismatched editorID

	DL_CHECK(a == b);  // formID match takes priority once both are resolved
}

DL_TEST(CraftQueue_ProducesOneUnitPerConfiguredInterval)
{
	CraftQueue queue(0.35);
	FakeStock stock;
	stock.counts["IronIngot"] = 5;
	stock.counts["Leather"] = 5;

	queue.Enqueue(MakeIronDaggerRecipe(), 2);

	int producedCount = 0;
	auto availability = [&](const ItemRef& item) { return stock.Query(item); };
	auto consume = [&](const ItemRef& item, std::uint32_t count) { stock.Take(item, count); };
	auto produce = [&](const Recipe&, std::uint32_t) { ++producedCount; };

	// Less than one interval: nothing produced yet.
	auto outcome = queue.Tick(0.30, availability, consume, produce);
	DL_CHECK(!outcome.unitProduced);
	DL_CHECK_EQ(producedCount, 0);

	// Crossing the interval boundary produces exactly one unit.
	outcome = queue.Tick(0.10, availability, consume, produce);
	DL_CHECK(outcome.unitProduced);
	DL_CHECK(!outcome.orderCompleted);
	DL_CHECK_EQ(producedCount, 1);
	DL_CHECK_EQ(stock.counts["IronIngot"], static_cast<std::uint32_t>(4));
	DL_CHECK_EQ(stock.counts["Leather"], static_cast<std::uint32_t>(4));

	// Second unit completes the order.
	outcome = queue.Tick(0.35, availability, consume, produce);
	DL_CHECK(outcome.unitProduced);
	DL_CHECK(outcome.orderCompleted);
	DL_CHECK(outcome.queueDrained);
	DL_CHECK_EQ(producedCount, 2);
	DL_CHECK(queue.IsEmpty());
}

DL_TEST(CraftQueue_LargeDeltaProducesMultipleUnitsInOneTick)
{
	CraftQueue queue(0.35);
	FakeStock stock;
	stock.counts["IronIngot"] = 10;
	stock.counts["Leather"] = 10;

	queue.Enqueue(MakeIronDaggerRecipe(), 3);

	int producedCount = 0;
	auto availability = [&](const ItemRef& item) { return stock.Query(item); };
	auto consume = [&](const ItemRef& item, std::uint32_t count) { stock.Take(item, count); };
	auto produce = [&](const Recipe&, std::uint32_t) { ++producedCount; };

	// One big frame hitch spanning more than 3 intervals.
	auto outcome = queue.Tick(1.10, availability, consume, produce);

	DL_CHECK(outcome.unitProduced);
	DL_CHECK(outcome.orderCompleted);
	DL_CHECK(outcome.queueDrained);
	DL_CHECK_EQ(producedCount, 3);
}

DL_TEST(CraftQueue_BlocksWithoutConsumingTimeWhenMaterialsMissing)
{
	CraftQueue queue(0.35);
	FakeStock stock;
	stock.counts["IronIngot"] = 0;  // missing ingredient
	stock.counts["Leather"] = 5;

	queue.Enqueue(MakeIronDaggerRecipe(), 1);

	int producedCount = 0;
	auto availability = [&](const ItemRef& item) { return stock.Query(item); };
	auto consume = [&](const ItemRef& item, std::uint32_t count) { stock.Take(item, count); };
	auto produce = [&](const Recipe&, std::uint32_t) { ++producedCount; };

	// Deliberately large delta while blocked: none of it may be banked,
	// otherwise materials reappearing after a long block would trigger a
	// burst of instant production covering the entire blocked stretch.
	auto outcome = queue.Tick(1.00, availability, consume, produce);
	DL_CHECK(outcome.blockedByMaterials);
	DL_CHECK(!outcome.unitProduced);
	DL_CHECK_EQ(producedCount, 0);

	stock.counts["IronIngot"] = 5;
	outcome = queue.Tick(0.01, availability, consume, produce);
	DL_CHECK(!outcome.unitProduced);  // only 0.01s has ever been banked
	DL_CHECK_EQ(producedCount, 0);

	// The remaining 0.34s completes the interval - proof the 1.00s spent
	// blocked was discarded rather than silently finishing the order early.
	outcome = queue.Tick(0.34, availability, consume, produce);
	DL_CHECK(outcome.unitProduced);
	DL_CHECK_EQ(producedCount, 1);
}

DL_TEST(CraftQueue_PreBlockPartialProgressSurvivesTheBlock)
{
	CraftQueue queue(0.35);
	FakeStock stock;
	stock.counts["IronIngot"] = 5;
	stock.counts["Leather"] = 5;

	queue.Enqueue(MakeIronDaggerRecipe(), 1);

	int producedCount = 0;
	auto availability = [&](const ItemRef& item) { return stock.Query(item); };
	auto consume = [&](const ItemRef& item, std::uint32_t count) { stock.Take(item, count); };
	auto produce = [&](const Recipe&, std::uint32_t) { ++producedCount; };

	// Bank 0.30s of real progress toward the 0.35s interval.
	auto outcome = queue.Tick(0.30, availability, consume, produce);
	DL_CHECK(!outcome.unitProduced);

	// Ingredient runs out mid-interval.
	stock.counts["IronIngot"] = 0;
	outcome = queue.Tick(1.00, availability, consume, produce);
	DL_CHECK(outcome.blockedByMaterials);
	DL_CHECK_EQ(producedCount, 0);

	// Ingredient comes back: only the missing 0.05s should be needed, since
	// the pre-block 0.30s was never discarded.
	stock.counts["IronIngot"] = 5;
	outcome = queue.Tick(0.05, availability, consume, produce);
	DL_CHECK(outcome.unitProduced);
	DL_CHECK_EQ(producedCount, 1);
}

DL_TEST(CraftQueue_PauseStopsProgressResumeContinues)
{
	CraftQueue queue(0.35);
	FakeStock stock;
	stock.counts["IronIngot"] = 5;
	stock.counts["Leather"] = 5;

	queue.Enqueue(MakeIronDaggerRecipe(), 1);
	queue.Pause();
	DL_CHECK(queue.IsPaused());

	int producedCount = 0;
	auto availability = [&](const ItemRef& item) { return stock.Query(item); };
	auto consume = [&](const ItemRef& item, std::uint32_t count) { stock.Take(item, count); };
	auto produce = [&](const Recipe&, std::uint32_t) { ++producedCount; };

	auto outcome = queue.Tick(10.0, availability, consume, produce);
	DL_CHECK(!outcome.unitProduced);
	DL_CHECK_EQ(producedCount, 0);

	queue.Resume();
	DL_CHECK(!queue.IsPaused());
	outcome = queue.Tick(0.35, availability, consume, produce);
	DL_CHECK(outcome.unitProduced);
	DL_CHECK_EQ(producedCount, 1);
}

DL_TEST(CraftQueue_CancelRemovesOrderById)
{
	CraftQueue queue(0.35);

	const std::size_t firstId = queue.Enqueue(MakeIronDaggerRecipe(), 1);
	const std::size_t secondId = queue.Enqueue(MakeIronDaggerRecipe(), 1);

	DL_CHECK_EQ(queue.Orders().size(), static_cast<std::size_t>(2));

	const bool cancelled = queue.Cancel(firstId);
	DL_CHECK(cancelled);
	DL_CHECK_EQ(queue.Orders().size(), static_cast<std::size_t>(1));
	DL_CHECK_EQ(queue.Orders().front().id, secondId);

	const bool cancelledAgain = queue.Cancel(firstId);
	DL_CHECK(!cancelledAgain);
}

DL_TEST(CraftQueue_FifoOrderIsPreserved)
{
	CraftQueue queue(0.35);
	FakeStock stock;
	stock.counts["IronIngot"] = 10;
	stock.counts["Leather"] = 10;

	const std::size_t firstId = queue.Enqueue(MakeIronDaggerRecipe(), 1);
	const std::size_t secondId = queue.Enqueue(MakeIronDaggerRecipe(), 1);

	DL_CHECK_EQ(queue.Orders().front().id, firstId);

	auto availability = [&](const ItemRef& item) { return stock.Query(item); };
	auto consume = [&](const ItemRef& item, std::uint32_t count) { stock.Take(item, count); };
	auto produce = [&](const Recipe&, std::uint32_t) {};

	queue.Tick(0.35, availability, consume, produce);

	DL_CHECK_EQ(queue.Orders().front().id, secondId);
}

DL_TEST(CraftQueue_SetSecondsPerUnitAppliesToTheNextUnitWithoutLosingProgress)
{
	CraftQueue queue(10.0);  // deliberately slow
	FakeStock stock;
	stock.counts["IronIngot"] = 10;
	stock.counts["Leather"] = 10;

	queue.Enqueue(MakeIronDaggerRecipe(), 1);

	auto availability = [&](const ItemRef& item) { return stock.Query(item); };
	auto consume = [&](const ItemRef& item, std::uint32_t count) { stock.Take(item, count); };
	int producedCount = 0;
	auto produce = [&](const Recipe&, std::uint32_t) { ++producedCount; };

	queue.Tick(9.0, availability, consume, produce);  // 9/10s in, not yet produced
	DL_CHECK_EQ(producedCount, 0);

	queue.SetSecondsPerUnit(0.35);  // config change applied live
	queue.Tick(0.35, availability, consume, produce);  // would need 1.0s more at the old rate
	DL_CHECK_EQ(producedCount, 1);
}
