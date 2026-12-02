// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for smithing xp.

#include "TestFramework.h"

#include "Engine/SmithingXp.h"

#include <cmath>

using namespace DwemerLogistics::Engine;

DL_TEST(SmithingXp_ZeroValueItemStillGrantsBaseXp)
{
	// 3 * 0^0.65 + 25 == 25 exactly.
	DL_CHECK_NEAR(SmithingXpSanityCheck(0.0), 25.0, 1e-9);
}

DL_TEST(SmithingXp_MatchesIndependentlyComputedReferenceValue)
{
	const double value = 25.0;
	const double expected = 3.0 * std::pow(value, 0.65) + 25.0;
	DL_CHECK_NEAR(SmithingXpSanityCheck(value), expected, 1e-9);
}

DL_TEST(SmithingXp_IsMonotonicallyIncreasingWithItemValue)
{
	const double low = SmithingXpSanityCheck(10.0);
	const double mid = SmithingXpSanityCheck(100.0);
	const double high = SmithingXpSanityCheck(1000.0);

	DL_CHECK(low < mid);
	DL_CHECK(mid < high);
}

DL_TEST(SmithingXp_NegativeValueIsClampedToZero)
{
	DL_CHECK_NEAR(SmithingXpSanityCheck(-50.0), SmithingXpSanityCheck(0.0), 1e-9);
}
