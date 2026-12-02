// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure container-name normalization; preserve UTF-8 bytes and use a default for blank input.

#pragma once

#include <string>
#include <string_view>

namespace DwemerLogistics::Engine
{
	// trim surrounding input whitespace without filtering UTF-8 name bytes.
	inline std::string ResolveContainerName(std::string_view a_name, std::string_view a_defaultName)
	{
		constexpr std::string_view whitespace = " \t\r\n\f\v";
		const auto first = a_name.find_first_not_of(whitespace);
		if (first == std::string_view::npos) return std::string(a_defaultName);
		const auto last = a_name.find_last_not_of(whitespace);
		return std::string(a_name.substr(first, last - first + 1));
	}
}
