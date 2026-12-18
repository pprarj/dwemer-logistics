// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Portable item identity: resolved FormID first, EditorID/plugin fallback across saves.

#pragma once

#include <cstdint>
#include <algorithm>
#include <cctype>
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
		std::uint32_t localFormID = 0;

		// Identity rule : a resolved runtime formID is trusted first
		// (stable for the lifetime of a running session, load-order-independent
		// because it is already resolved). If either side lacks a formID, fall
		// back to editorID + pluginName, matching the rematch strategy required
		// by for cross-save persistence.
		bool operator==(const ItemRef& other) const
		{
			const auto samePlugin = [&]() { return pluginName.size() == other.pluginName.size() &&
				std::equal(pluginName.begin(), pluginName.end(), other.pluginName.begin(), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }); };
			if (formID != 0 && other.formID != 0) {
				return formID == other.formID;
			}
			if (localFormID && other.localFormID && !pluginName.empty() && !other.pluginName.empty()) {
				return localFormID == other.localFormID && samePlugin();
			}
			return !editorID.empty() && !other.editorID.empty() &&
			       !pluginName.empty() && !other.pluginName.empty() &&
			       editorID == other.editorID && samePlugin();
		}

		bool operator!=(const ItemRef& other) const { return !(*this == other); }
	};
}
