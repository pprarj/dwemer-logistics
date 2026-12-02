// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Portable item identity: resolved FormID first, EditorID/plugin fallback across saves.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DwemerLogistics::Engine
{
	struct ItemRef
	{
		std::uint32_t formID = 0;
		std::string editorID;
		std::string pluginName;
		std::vector<std::string> keywords;
		std::string formType;

		// Identity rule : a resolved runtime formID is trusted first
		// (stable for the lifetime of a running session, load-order-independent
		// because it is already resolved). If either side lacks a formID, fall
		// back to editorID + pluginName, matching the rematch strategy required
		// by for cross-save persistence.
		bool operator==(const ItemRef& other) const
		{
			if (formID != 0 && other.formID != 0) {
				return formID == other.formID;
			}
			return !editorID.empty() && !other.editorID.empty() &&
			       !pluginName.empty() && !other.pluginName.empty() &&
			       editorID == other.editorID && pluginName == other.pluginName;
		}

		bool operator!=(const ItemRef& other) const { return !(*this == other); }
	};
}
