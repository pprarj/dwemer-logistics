// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Case-insensitive substring matching for the panel search fields.

#pragma once

#include <algorithm>
#include <cctype>
#include <string_view>

namespace DwemerLogistics::Engine
{
	[[nodiscard]] inline bool NameMatchesFilter(std::string_view a_name, std::string_view a_needle)
	{
		if (a_needle.empty()) {
			return true;
		}
		const auto it = std::search(a_name.begin(), a_name.end(), a_needle.begin(), a_needle.end(),
			[](unsigned char a_lhs, unsigned char a_rhs) { return std::tolower(a_lhs) == std::tolower(a_rhs); });
		return it != a_name.end();
	}
}
