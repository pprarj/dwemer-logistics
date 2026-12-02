// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Comparable distance only within one cell or one exterior worldspace.
// Raw coordinates from unrelated interiors can be numerically close and must not match.

#include "CellProximity.h"

#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESWorldSpace.h"

namespace DwemerLogistics::EngineBound::CellProximity
{
	std::optional<float> ComparableDistance(RE::TESObjectREFR* a_from, RE::TESObjectREFR* a_to)
	{
		if (!a_from || !a_to) {
			return std::nullopt;
		}

		auto* cellFrom = a_from->GetParentCell();
		auto* cellTo = a_to->GetParentCell();
		if (!cellFrom || !cellTo) {
			return std::nullopt;
		}

		if (cellFrom == cellTo) {
			return a_from->GetPosition().GetDistance(a_to->GetPosition());
		}

		// Different cells: only comparable if both are exterior cells that
		// share the same worldspace (one continuous coordinate grid) -
		// confirmed real fields in TESObjectCELL.h (IsInteriorCell,
		// GetRuntimeData.worldSpace).
		if (!cellFrom->IsInteriorCell() && !cellTo->IsInteriorCell() && cellFrom->GetRuntimeData().worldSpace &&
			cellFrom->GetRuntimeData().worldSpace == cellTo->GetRuntimeData().worldSpace) {
			return a_from->GetPosition().GetDistance(a_to->GetPosition());
		}

		return std::nullopt;
	}
}
