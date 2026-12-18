// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Deterministic destination selection: blacklist, explicit rules, priority,
// distance, existing quantity, then reference FormID. Never split a stack.

#include "AmbiguityResolver.h"

#include <algorithm>
#include <format>

namespace DwemerLogistics::Engine
{
	namespace
	{
		bool IsEligible(const ContainerCandidate& candidate, bool ruleMatched)
		{
			switch (candidate.config->mode) {
			case ContainerMode::ContentMatch:
				return candidate.alreadyContainsItem;
			case ContainerMode::RuleBased:
				return ruleMatched;
			case ContainerMode::Both:
				return ruleMatched || candidate.alreadyContainsItem;
			}
			return false;
		}

		// Narrows `candidates` to only the entries whose Key(candidate) equals
		// the best value found (largest if a comparator less-than is given, so
		// callers pass -distance to get "smallest distance wins" out of a
		// "keep the largest key" narrowing step). Order-independent by
		// construction: the result depends only on each candidate's own key,
		// never on its position in the input.
		template <typename KeyFn>
		void NarrowToBest(std::vector<ContainerCandidate>& candidates, KeyFn key)
		{
			if (candidates.size() <= 1) {
				return;
			}

			auto best = key(candidates.front());
			for (const auto& candidate : candidates) {
				const auto value = key(candidate);
				if (value > best) {
					best = value;
				}
			}

			std::vector<ContainerCandidate> narrowed;
			for (auto& candidate : candidates) {
				if (key(candidate) == best) {
					narrowed.push_back(candidate);
				}
			}
			candidates = std::move(narrowed);
		}
	}

	RoutingDecision AmbiguityResolver::Resolve(const ItemRef& item, std::vector<ContainerCandidate> candidates, const FormListMatcher& lists)
	{
		// Step 1: explicit blacklist eliminates, unconditionally.
		std::vector<ContainerCandidate> survivors;
		for (auto& candidate : candidates) {
			// Unavailable lists invalidate the whole destination, including Content
			// and Both; do not turn an unknown exclusion into permission to move.
			if (!RulesEvaluable(candidate.config->rules, lists) || !RulesEvaluable(candidate.config->blacklist, lists)) continue;
			if (!AnyRuleMatches(candidate.config->blacklist, item, lists, true)) {
				survivors.push_back(candidate);
			}
		}

		// Eligibility (CONTENT_MATCH / RULE_BASED / BOTH) - a container that
		// does not match the item at all is not a candidate, not merely a
		// deprioritized one.
		std::vector<std::pair<ContainerCandidate, bool>> eligible;
		for (auto& candidate : survivors) {
			const bool ruleMatched = AnyRuleMatches(candidate.config->rules, item, lists);
			if (IsEligible(candidate, ruleMatched)) {
				eligible.emplace_back(candidate, ruleMatched);
			}
		}

		if (eligible.empty()) {
			return RoutingDecision{ false, 0, "no eligible container (blacklisted or no match)" };
		}

		// Step 2: explicit rule match beats content-only match.
		std::vector<ContainerCandidate> byRule;
		{
			bool anyRuleMatched = false;
			for (const auto& [candidate, ruleMatched] : eligible) {
				if (ruleMatched) {
					anyRuleMatched = true;
					break;
				}
			}
			for (const auto& [candidate, ruleMatched] : eligible) {
				if (!anyRuleMatched || ruleMatched) {
					byRule.push_back(candidate);
				}
			}
		}

		// Step 3: higher priority wins.
		NarrowToBest(byRule, [](const ContainerCandidate& c) { return c.config->priority; });

		// Step 4: smaller distance wins (negate so NarrowToBest's "largest
		// key wins" reduction keeps the smallest distance).
		NarrowToBest(byRule, [](const ContainerCandidate& c) { return -c.distance; });

		// Step 5: larger existing quantity wins.
		NarrowToBest(byRule, [](const ContainerCandidate& c) { return static_cast<std::int64_t>(c.currentQuantityOfItem); });

		// Step 6: smaller FormID wins (final, always-deterministic tie-break).
		NarrowToBest(byRule, [](const ContainerCandidate& c) { return -static_cast<std::int64_t>(c.config->containerFormID); });

		const ContainerCandidate& winner = byRule.front();
		return RoutingDecision{
			true,
			winner.config->containerFormID,
			std::format("winner: {} (priority={}, distance={:.1f}, quantity={})",
				winner.config->displayName, winner.config->priority, winner.distance, winner.currentQuantityOfItem)
		};
	}
}
