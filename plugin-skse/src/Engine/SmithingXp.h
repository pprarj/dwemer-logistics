// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Reference XP formula used by tests. Production calls the engine recipe XP path.

#pragma once

namespace DwemerLogistics::Engine
{
	// XP = 3 * (item value) ^ 0.65 + 25, Smithing only.
	double SmithingXpSanityCheck(double itemValue);
}
