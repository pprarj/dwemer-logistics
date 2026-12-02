// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for router graph.

#include "TestFramework.h"

#include "Engine/RouterGraph.h"

using namespace DwemerLogistics::Engine;

DL_TEST(RouterGraph_SimpleEdgeIsAccepted)
{
	RouterGraph graph;
	DL_CHECK(graph.TryAddFallbackEdge(0x100, 0x200));
}

DL_TEST(RouterGraph_RejectsSelfLoop)
{
	RouterGraph graph;
	DL_CHECK(!graph.TryAddFallbackEdge(0x100, 0x100));
}

DL_TEST(RouterGraph_RejectsDirectTwoNodeCycle)
{
	RouterGraph graph;
	DL_CHECK(graph.TryAddFallbackEdge(0x100, 0x200));
	// 0x200 -> 0x100 would close the loop 0x100 -> 0x200 -> 0x100.
	DL_CHECK(!graph.TryAddFallbackEdge(0x200, 0x100));
}

DL_TEST(RouterGraph_RejectsLongerChainCycle)
{
	RouterGraph graph;
	DL_CHECK(graph.TryAddFallbackEdge(0x100, 0x200));
	DL_CHECK(graph.TryAddFallbackEdge(0x200, 0x300));
	DL_CHECK(graph.TryAddFallbackEdge(0x300, 0x400));
	// Closing 0x400 -> 0x100 would cycle the whole chain.
	DL_CHECK(!graph.TryAddFallbackEdge(0x400, 0x100));
}

DL_TEST(RouterGraph_AllowsConvergingButNonCyclicFallbacks)
{
	RouterGraph graph;
	// Two independent routers both falling back to the same non-classified
	// container: not a cycle, must be accepted.
	DL_CHECK(graph.TryAddFallbackEdge(0x100, 0x999));
	DL_CHECK(graph.TryAddFallbackEdge(0x200, 0x999));
}

DL_TEST(RouterGraph_RemovingAnEdgeAllowsTheCycleAfterwards)
{
	RouterGraph graph;
	DL_CHECK(graph.TryAddFallbackEdge(0x100, 0x200));
	DL_CHECK(!graph.TryAddFallbackEdge(0x200, 0x100));

	graph.RemoveFallbackEdge(0x100);
	DL_CHECK(graph.TryAddFallbackEdge(0x200, 0x100));
}
