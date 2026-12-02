// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Comparable distance only within one cell or one exterior worldspace.
// Raw coordinates from unrelated interiors can be numerically close and must not match.

#pragma once

#include <optional>

namespace RE
{
	class TESObjectREFR;
}

namespace DwemerLogistics::EngineBound::CellProximity
{
	// Returns the real distance between a_from and a_to only when their
	// positions are actually comparable (same cell, or both in the same
	// exterior worldspace) - nullopt otherwise. Callers should treat
	// nullopt as "not in range" for a hard radius cutoff, or as "worst
	// possible" for a distance-based tie-break, never as 0 or infinity by
	// silent default.
	std::optional<float> ComparableDistance(RE::TESObjectREFR* a_from, RE::TESObjectREFR* a_to);
}
