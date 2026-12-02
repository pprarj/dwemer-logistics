// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Reference XP formula used by tests. Production calls the engine recipe XP path.

#include "SmithingXp.h"

#include <cmath>

namespace DwemerLogistics::Engine
{
	double SmithingXpSanityCheck(double itemValue)
	{
		if (itemValue < 0.0) {
			itemValue = 0.0;
		}
		return 3.0 * std::pow(itemValue, 0.65) + 25.0;
	}
}
