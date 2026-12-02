// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure Tier 1/2 compartment weight-limit calculation (500/1000 units).

#include "StashCapacity.h"

namespace DwemerLogistics::Engine
{
	std::uint32_t MaxUnitsThatFit(
		float a_currentWeight, float a_maxWeight, float a_unitWeight, std::uint32_t a_requestedCount)
	{
		if (a_requestedCount == 0) {
			return 0;
		}
		if (a_unitWeight <= 0.0f) {
			return a_requestedCount;
		}

		const float remaining = a_maxWeight - a_currentWeight;
		if (remaining <= 0.0f) {
			return 0;
		}

		const auto fits = static_cast<std::uint32_t>(remaining / a_unitWeight);
		return fits < a_requestedCount ? fits : a_requestedCount;
	}
}
