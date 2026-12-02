// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Registered container identity, display name, routing rules and global availability.
// Fallback edges are checked for cycles before applying configuration.

#pragma once

#include "ItemRef.h"

#include <cstdint>
#include <string>
#include <vector>

namespace DwemerLogistics::Engine
{
	struct MatchRule
	{
		enum class Kind
		{
			FormIdentity,  // matches a specific resolved form (ItemRef identity)
			Keyword,       // matches any item carrying this keyword
			FormType       // matches any item of this form type
		};

		Kind kind = Kind::Keyword;
		ItemRef formIdentity;  // used when kind == FormIdentity
		std::string keyword;   // used when kind == Keyword
		std::string formType;  // used when kind == FormType

		bool Matches(const ItemRef& item) const
		{
			switch (kind) {
			case Kind::FormIdentity:
				return formIdentity == item;
			case Kind::Keyword:
				for (const auto& k : item.keywords) {
					if (k == keyword) {
						return true;
					}
				}
				return false;
			case Kind::FormType:
				return formType == item.formType;
			}
			return false;
		}
	};

	inline bool AnyRuleMatches(const std::vector<MatchRule>& rules, const ItemRef& item)
	{
		for (const auto& rule : rules) {
			if (rule.Matches(item)) {
				return true;
			}
		}
		return false;
	}

	enum class ContainerMode
	{
		ContentMatch,  // accepts anything it already holds at least 1 unit of
		RuleBased,     // accepts only items matching an explicit whitelist rule
		Both           // accepts on either condition
	};

	struct ContainerConfig
	{
		// Resolved reference formID (session-stable identity - see ItemRef
		// identity rule in). This doubles as the final,
		// always-deterministic tie-break key required by step 6.
		std::uint32_t containerFormID = 0;

		std::string displayName;

		// Player-assigned priority, default 0.
		int priority = 0;

		ContainerMode mode = ContainerMode::ContentMatch;

		std::vector<MatchRule> rules;
		std::vector<MatchRule> blacklist;

		bool isRouter = false;

		// Fallback target for a router's unmatched items. 0 means
		// "no fallback configured" - unmatched items stay in the router.
		// ASSUMPTION : this explicit fallback edge is also the
		// only edge used by RouterGraph's cycle detection. requires
		// rejecting cycles "at configuration time," which only has a concrete
		// meaning for a static, explicit relationship; the general case (two
		// rule-based routers whose *dynamic* per-item resolution could bounce
		// an item back and forth) is not covered by a static graph and is
		// flagged in instead of silently ignored.
		std::uint32_t routerFallbackFormID = 0;

		// opt-in for the Tier 3 automaton's global
		// distribution ("distribuicao remota" - the mod's core feature,
		// reused at any distance/cell instead of the usual proximity radius).
		// Deliberately player-controlled per container, never implied by
		// anything else (isRouter, priority, etc.) - only the Tier 3
		// automaton's own deposit path is allowed to look at this; the
		// manual hotkey and Tier 1/2 automaton stash never do, by design
		// (confirmed: global reach is a Tier 3-exclusive benefit).
		bool globallyAvailable = false;
	};

	// Per-decision context for one candidate container, evaluated fresh for
	// each item being routed (distance and current quantity both change as
	// the player moves and as containers fill up).
	struct ContainerCandidate
	{
		const ContainerConfig* config = nullptr;
		float distance = 0.0f;
		std::uint32_t currentQuantityOfItem = 0;
		bool alreadyContainsItem = false;
	};
}
