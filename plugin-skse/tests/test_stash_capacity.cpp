// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for stash capacity.

#include "TestFramework.h"

#include "Engine/StashCapacity.h"

using namespace DwemerLogistics::Engine;

DL_TEST(StashCapacity_AllRequestedUnitsFitWhenRoomEnough)
{
	DL_CHECK_EQ(MaxUnitsThatFit(0.0f, 500.0f, 10.0f, 5), static_cast<std::uint32_t>(5));
}

DL_TEST(StashCapacity_ClampsToWhatActuallyFits)
{
	// 500 max, 480 already used, 10 weight/unit -> only 2 fit even though 5 were requested.
	DL_CHECK_EQ(MaxUnitsThatFit(480.0f, 500.0f, 10.0f, 5), static_cast<std::uint32_t>(2));
}

DL_TEST(StashCapacity_ZeroWhenAlreadyFull)
{
	DL_CHECK_EQ(MaxUnitsThatFit(500.0f, 500.0f, 1.0f, 3), static_cast<std::uint32_t>(0));
}

DL_TEST(StashCapacity_ZeroWhenOverCapacityAlready)
{
	// Should never happen in practice, but must not underflow/return garbage.
	DL_CHECK_EQ(MaxUnitsThatFit(600.0f, 500.0f, 1.0f, 3), static_cast<std::uint32_t>(0));
}

DL_TEST(StashCapacity_WeightlessItemsAreOnlyLimitedByRequestedCount)
{
	DL_CHECK_EQ(MaxUnitsThatFit(499.0f, 500.0f, 0.0f, 1000), static_cast<std::uint32_t>(1000));
}

DL_TEST(StashCapacity_ZeroRequestedIsAlwaysZero)
{
	DL_CHECK_EQ(MaxUnitsThatFit(0.0f, 500.0f, 10.0f, 0), static_cast<std::uint32_t>(0));
}
