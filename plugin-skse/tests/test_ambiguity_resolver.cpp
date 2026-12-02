// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for ambiguity resolver.

#include "TestFramework.h"

#include "Engine/AmbiguityResolver.h"

#include <algorithm>

using namespace DwemerLogistics::Engine;

namespace
{
	ItemRef MakeItem(const char* editorID, const char* keyword = nullptr, const char* formType = "MISC")
	{
		ItemRef item;
		item.editorID = editorID;
		item.pluginName = "Skyrim.esm";
		item.formType = formType;
		if (keyword) {
			item.keywords.push_back(keyword);
		}
		return item;
	}

	ContainerConfig MakeConfig(std::uint32_t formID, const char* name, int priority = 0)
	{
		ContainerConfig config;
		config.containerFormID = formID;
		config.displayName = name;
		config.priority = priority;
		config.mode = ContainerMode::ContentMatch;
		return config;
	}
}

DL_TEST(AmbiguityResolver_NoCandidatesMeansNoWinner)
{
	const ItemRef item = MakeItem("IronIngot");
	const auto decision = AmbiguityResolver::Resolve(item, {});
	DL_CHECK(!decision.hasWinner);
}

DL_TEST(AmbiguityResolver_OnlyEligibleCandidateWins)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig contentContainer = MakeConfig(0x100, "Chest A");
	ContainerConfig ruleContainer = MakeConfig(0x200, "Chest B");
	ruleContainer.mode = ContainerMode::RuleBased;
	// No matching rule and does not already contain the item: ineligible.

	std::vector<ContainerCandidate> candidates = {
		{ &contentContainer, 100.0f, /*quantity*/ 3, /*alreadyContains*/ true },
		{ &ruleContainer, 50.0f, 0, false },
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	DL_CHECK(decision.hasWinner);
	DL_CHECK_EQ(decision.winnerFormID, static_cast<std::uint32_t>(0x100));
}

DL_TEST(AmbiguityResolver_BlacklistEliminatesRegardlessOfOtherCriteria)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig blacklisted = MakeConfig(0x100, "Chest A", /*priority*/ 100);
	blacklisted.blacklist.push_back(MatchRule{ MatchRule::Kind::FormIdentity, item, "", "" });

	ContainerConfig fallback = MakeConfig(0x200, "Chest B", /*priority*/ 0);

	std::vector<ContainerCandidate> candidates = {
		{ &blacklisted, 10.0f, 99, true },  // would win on every other criterion
		{ &fallback, 500.0f, 0, true },
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	DL_CHECK(decision.hasWinner);
	DL_CHECK_EQ(decision.winnerFormID, static_cast<std::uint32_t>(0x200));
}

DL_TEST(AmbiguityResolver_ExplicitRuleBeatsContentMatch)
{
	const ItemRef item = MakeItem("IronIngot", "VendorItemOreIngot");

	ContainerConfig contentOnly = MakeConfig(0x100, "Chest A");
	contentOnly.mode = ContainerMode::ContentMatch;

	ContainerConfig ruleBased = MakeConfig(0x200, "Chest B");
	ruleBased.mode = ContainerMode::RuleBased;
	ruleBased.rules.push_back(MatchRule{ MatchRule::Kind::Keyword, ItemRef{}, "VendorItemOreIngot", "" });

	// Content-only container is closer and has higher existing quantity -
	// every criterion after step 2 would favor it, but step 2 must still
	// decide in favor of the explicit rule match.
	std::vector<ContainerCandidate> candidates = {
		{ &contentOnly, 1.0f, 999, true },
		{ &ruleBased, 1000.0f, 0, false },
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	DL_CHECK(decision.hasWinner);
	DL_CHECK_EQ(decision.winnerFormID, static_cast<std::uint32_t>(0x200));
}

DL_TEST(AmbiguityResolver_HigherPriorityWinsAmongEqualRuleStatus)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig low = MakeConfig(0x100, "Chest A", /*priority*/ 1);
	ContainerConfig high = MakeConfig(0x200, "Chest B", /*priority*/ 5);

	std::vector<ContainerCandidate> candidates = {
		{ &low, 10.0f, 5, true },
		{ &high, 1000.0f, 0, true },  // farther and emptier, but higher priority
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	DL_CHECK_EQ(decision.winnerFormID, static_cast<std::uint32_t>(0x200));
}

DL_TEST(AmbiguityResolver_SmallerDistanceWinsAmongEqualPriority)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig near = MakeConfig(0x100, "Chest A", 0);
	ContainerConfig far = MakeConfig(0x200, "Chest B", 0);

	std::vector<ContainerCandidate> candidates = {
		{ &near, 50.0f, 0, true },
		{ &far, 500.0f, 999, true },  // more stock, but farther
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	DL_CHECK_EQ(decision.winnerFormID, static_cast<std::uint32_t>(0x100));
}

DL_TEST(AmbiguityResolver_HigherQuantityWinsAmongEqualDistance)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig fewer = MakeConfig(0x100, "Chest A", 0);
	ContainerConfig more = MakeConfig(0x200, "Chest B", 0);

	std::vector<ContainerCandidate> candidates = {
		{ &fewer, 100.0f, 2, true },
		{ &more, 100.0f, 9, true },
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	DL_CHECK_EQ(decision.winnerFormID, static_cast<std::uint32_t>(0x200));
}

DL_TEST(AmbiguityResolver_SmallerFormIdIsFinalDeterministicTieBreak)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig a = MakeConfig(0x300, "Chest A", 0);
	ContainerConfig b = MakeConfig(0x100, "Chest B", 0);

	std::vector<ContainerCandidate> candidates = {
		{ &a, 100.0f, 5, true },
		{ &b, 100.0f, 5, true },  // fully tied except FormID
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	DL_CHECK_EQ(decision.winnerFormID, static_cast<std::uint32_t>(0x100));
}

DL_TEST(AmbiguityResolver_ResultIsIndependentOfInputOrder)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig a = MakeConfig(0x300, "Chest A", 2);
	ContainerConfig b = MakeConfig(0x100, "Chest B", 5);
	ContainerConfig c = MakeConfig(0x200, "Chest C", 5);  // ties with B on priority

	std::vector<ContainerCandidate> forward = {
		{ &a, 10.0f, 100, true },
		{ &b, 10.0f, 1, true },
		{ &c, 10.0f, 1, true },
	};
	std::vector<ContainerCandidate> shuffled = { forward[2], forward[0], forward[1] };

	const auto decision1 = AmbiguityResolver::Resolve(item, forward);
	const auto decision2 = AmbiguityResolver::Resolve(item, shuffled);

	DL_CHECK_EQ(decision1.winnerFormID, decision2.winnerFormID);
	DL_CHECK_EQ(decision1.winnerFormID, static_cast<std::uint32_t>(0x100));  // B: priority 5, smaller FormID than C
}

DL_TEST(AmbiguityResolver_NeverSplitsAStackAlwaysOneWinner)
{
	const ItemRef item = MakeItem("IronIngot");

	ContainerConfig a = MakeConfig(0x100, "Chest A", 0);
	ContainerConfig b = MakeConfig(0x200, "Chest B", 0);

	std::vector<ContainerCandidate> candidates = {
		{ &a, 100.0f, 5, true },
		{ &b, 100.0f, 5, true },
	};

	const auto decision = AmbiguityResolver::Resolve(item, candidates);
	// A RoutingDecision names exactly one winnerFormID - there is no way for
	// this API to express "split between A and B".
	DL_CHECK(decision.hasWinner);
	DL_CHECK(decision.winnerFormID == static_cast<std::uint32_t>(0x100) ||
		decision.winnerFormID == static_cast<std::uint32_t>(0x200));
}
