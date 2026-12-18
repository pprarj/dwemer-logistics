// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#include "RuleEvaluation.h"
#include "ContainerPresets.h"
#include "Engine/FormListMembership.h"
#include "RE/B/BGSListForm.h"
#include <unordered_map>

namespace DwemerLogistics::EngineBound
{
	Engine::FormListMatcher BuildFormListMatcher(const std::vector<const Engine::ContainerConfig*>& configs)
	{
		std::unordered_map<std::string, Engine::FormListExpansion> memberships;
		const auto collect = [&](auto&& self, const std::vector<Engine::MatchRule>& rules) -> void {
			for (const auto& rule : rules) {
				if (rule.kind == Engine::MatchRule::Kind::FormList) {
					const auto key = Engine::StableFormKey(rule.formIdentity);
					if (memberships.contains(key)) continue;
					const auto resolution = ContainerPresets::Resolve(rule.formIdentity, Engine::PresetFormKind::FormList);
					if (!resolution.formID || !resolution.error.empty()) {
						spdlog::warn("RuleEvaluation: unavailable FormList {}: {}; destinations using it are ineligible", key, resolution.error);
						memberships.emplace(key, Engine::FormListExpansion{{}, false}); continue;
					}
					bool providerComplete = true;
					auto expanded = Engine::ExpandFormList(resolution.formID, [&](std::uint32_t id) {
						std::vector<Engine::FormListMember> members;
						if (auto* list = RE::TESForm::LookupByID<RE::BGSListForm>(id)) {
							// CommonLib ForEachForm includes both plugin and script-added forms.
							list->ForEachForm([&](RE::TESForm* form) {
								if (members.size() >= 4096) { providerComplete = false; return RE::BSContainer::ForEachResult::kStop; }
								members.push_back({form->GetFormID(), form->As<RE::BGSListForm>() != nullptr});
								return RE::BSContainer::ForEachResult::kContinue;
							});
						} else providerComplete = false;
						return members;
					});
					if (!providerComplete || !expanded.complete) {
						expanded.complete = false;
						expanded.items.clear(); spdlog::warn("RuleEvaluation: FormList {} incomplete or exceeds depth/node limits; no membership accepted", key);
					}
					memberships.emplace(key, std::move(expanded));
				}
				self(self, rule.children);
			}
		};
		for (const auto* config : configs) { collect(collect, config->rules); collect(collect, config->blacklist); }
		return [memberships = std::move(memberships)](const Engine::ItemRef& list, const Engine::ItemRef& item) -> std::optional<bool> {
			const auto found = memberships.find(Engine::StableFormKey(list));
			if (found == memberships.end() || !found->second.complete) return std::nullopt;
			return found->second.items.contains(item.formID);
		};
	}
}
