// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Deterministic destination selection: blacklist, explicit rules, priority,
// distance, existing quantity, then reference FormID. Never split a stack.

#pragma once

#include "ContainerConfig.h"

#include <optional>
#include <string>
#include <vector>

namespace DwemerLogistics::Engine
{
	struct RoutingDecision
	{
		bool hasWinner = false;
		std::uint32_t winnerFormID = 0;

		// Human-readable reason the winner was chosen (or why there was no
		// winner), for the EngineBound layer to log per.
		std::string reason;
	};

	class AmbiguityResolver
	{
	public:
		// candidates does not need to be pre-filtered for eligibility - this
		// function applies the CONTENT_MATCH/RULE_BASED/BOTH eligibility check
		// itself before running the tie-break order.
		static RoutingDecision Resolve(const ItemRef& item, std::vector<ContainerCandidate> candidates, const FormListMatcher& lists = {});
	};
}
