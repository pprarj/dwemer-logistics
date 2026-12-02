// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure directed fallback graph, rejecting cycles at configuration time.
// Dynamic matching destinations are resolved from current rules and inventory contents.

#pragma once

#include <cstdint>
#include <unordered_map>

namespace DwemerLogistics::Engine
{
	class RouterGraph
	{
	public:
		// Returns false (and does not register the edge) if fromRouterFormID
		// -> toFormID would close a cycle among fallback edges, including the
		// trivial self-loop (fromRouterFormID == toFormID).
		bool TryAddFallbackEdge(std::uint32_t fromRouterFormID, std::uint32_t toFormID);

		void RemoveFallbackEdge(std::uint32_t fromRouterFormID);

		bool WouldCreateCycle(std::uint32_t fromRouterFormID, std::uint32_t toFormID) const;

	private:
		// Each router has at most one fallback edge, so this is enough to
		// represent the whole graph and to walk it looking for a cycle.
		std::unordered_map<std::uint32_t, std::uint32_t> m_fallbackEdges;
	};
}
