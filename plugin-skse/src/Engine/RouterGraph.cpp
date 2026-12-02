// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure directed fallback graph, rejecting cycles at configuration time.
// Dynamic matching destinations are resolved from current rules and inventory contents.

#include "RouterGraph.h"

#include <unordered_set>

namespace DwemerLogistics::Engine
{
	bool RouterGraph::WouldCreateCycle(std::uint32_t fromRouterFormID, std::uint32_t toFormID) const
	{
		if (fromRouterFormID == toFormID) {
			return true;  // self-loop
		}

		// Walk the fallback chain starting at toFormID. If it ever reaches
		// fromRouterFormID, adding fromRouterFormID -> toFormID would close a
		// cycle. A visited set guards against any pre-existing cycle (should
		// never happen if every edge was added through TryAddFallbackEdge, but
		// walking defensively costs nothing here).
		std::unordered_set<std::uint32_t> visited;
		std::uint32_t current = toFormID;
		while (true) {
			if (current == fromRouterFormID) {
				return true;
			}
			if (!visited.insert(current).second) {
				return false;  // pre-existing cycle not involving fromRouterFormID
			}
			const auto it = m_fallbackEdges.find(current);
			if (it == m_fallbackEdges.end()) {
				return false;  // chain ends without looping back
			}
			current = it->second;
		}
	}

	bool RouterGraph::TryAddFallbackEdge(std::uint32_t fromRouterFormID, std::uint32_t toFormID)
	{
		if (WouldCreateCycle(fromRouterFormID, toFormID)) {
			return false;
		}
		m_fallbackEdges[fromRouterFormID] = toFormID;
		return true;
	}

	void RouterGraph::RemoveFallbackEdge(std::uint32_t fromRouterFormID)
	{
		m_fallbackEdges.erase(fromRouterFormID);
	}
}
