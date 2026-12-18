// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Registered container identity, display name, routing rules and global availability.
// Fallback edges are checked for cycles before applying configuration.

#pragma once

#include "ItemRef.h"
#include "InventoryType.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace DwemerLogistics::Engine
{
	using FormListMatcher = std::function<std::optional<bool>(const ItemRef&, const ItemRef&)>;
	struct MatchRule
	{
		enum class Kind
		{
			FormIdentity,  // matches a specific resolved form (ItemRef identity)
			Keyword,       // matches any item carrying this keyword
			FormType,      // matches any item of this form type
			FormList,
			All,
			Any
		};

		Kind kind = Kind::Keyword;
		ItemRef formIdentity;  // used when kind == FormIdentity
		std::string keyword;   // used when kind == Keyword
		std::string formType;  // used when kind == FormType
		std::vector<MatchRule> children;  // All / Any only

		bool Matches(const ItemRef& item, const FormListMatcher& lists = {}, unsigned depth = 0, bool exclusion = false) const
		{
			if (depth > 8) return exclusion;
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
				return !InventoryTypeSignature(formType).empty() &&
					InventoryTypeSignature(formType) == InventoryTypeSignature(item.formType);
			case Kind::FormList:
				return lists ? lists(formIdentity, item).value_or(exclusion) : exclusion;
			case Kind::All:
			case Kind::Any:
				if (children.empty()) return false;
				for (const auto& child : children) {
					const bool matched = child.Matches(item, lists, depth + 1, exclusion);
					if (kind == Kind::All && !matched) return false;
					if (kind == Kind::Any && matched) return true;
				}
				return kind == Kind::All;
			}
			return false;
		}
	};

	inline bool AnyRuleMatches(const std::vector<MatchRule>& rules, const ItemRef& item, const FormListMatcher& lists = {}, bool exclusion = false)
	{
		for (const auto& rule : rules) {
			if (rule.Matches(item, lists, 0, exclusion)) {
				return true;
			}
		}
		return false;
	}

	inline bool RulesEvaluable(const std::vector<MatchRule>& rules, const FormListMatcher& lists)
	{
		for (const auto& rule : rules) {
			if (rule.kind == MatchRule::Kind::FormList && (!lists || !lists(rule.formIdentity, ItemRef{}).has_value())) return false;
			if (!RulesEvaluable(rule.children, lists)) return false;
		}
		return true;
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
		ItemRef routerFallbackIdentity;

		// opt-in for the Tier 3 automaton's global
		// distribution ("distribuicao remota" - the mod's core feature,
		// reused at any distance/cell instead of the usual proximity radius).
		// Deliberately player-controlled per container, never implied by
		// anything else (isRouter, priority, etc.) - only the Tier 3
		// automaton's own deposit path is allowed to look at this; the
		// manual hotkey and Tier 1/2 automaton stash never do, by design
		// (confirmed: global reach is a Tier 3-exclusive benefit).
		bool globallyAvailable = false;

		// Empty origin denotes a manually registered or legacy container. External
		// defaults never replace any saved configuration without explicit approval.
		std::string presetOrigin;
		bool manualOverride = true;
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

	inline bool AcceptsRouterFallback(const ContainerConfig& config, const ItemRef& item, const FormListMatcher& lists)
	{
		// Fallback is a catch-all, but exclusions and unavailable filters still
		// protect the destination. It does not require the allow list to match.
		return RulesEvaluable(config.rules, lists) && RulesEvaluable(config.blacklist, lists) &&
			!AnyRuleMatches(config.blacklist, item, lists, true);
	}
}
