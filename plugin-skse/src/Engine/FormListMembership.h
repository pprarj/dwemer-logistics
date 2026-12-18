// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#pragma once
#include <cstdint>
#include <functional>
#include <unordered_set>
#include <vector>

namespace DwemerLogistics::Engine
{
	struct FormListMember { std::uint32_t id; bool isList; };
	using FormListProvider = std::function<std::vector<FormListMember>(std::uint32_t)>;
	struct FormListExpansion { std::unordered_set<std::uint32_t> items; bool complete = true; };
	// Flatten a bounded directed graph. Cycles are visited once; an exceeded
	// limit invalidates the entire result rather than creating partial matches.
	inline FormListExpansion ExpandFormList(std::uint32_t root, const FormListProvider& provider)
	{
		FormListExpansion result;
		std::unordered_set<std::uint32_t> visited;
		std::size_t nodes = 0;
		const auto visit = [&](auto&& self, std::uint32_t id, unsigned depth) -> void {
			if (visited.contains(id) || !result.complete) return;
			if (depth > 8) { result.complete = false; return; }
			visited.insert(id);
			for (const auto& child : provider(id)) {
				if (++nodes > 4096) { result.complete = false; break; }
				if (child.isList) self(self, child.id, depth + 1);
				else if (child.id) result.items.insert(child.id);
			}
		};
		visit(visit, root, 0);
		if (!result.complete) result.items.clear();
		return result;
	}
}
