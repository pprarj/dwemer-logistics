// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#pragma once

#include "ContainerConfig.h"
#include <functional>
#include <string_view>

namespace DwemerLogistics::Engine
{
	std::string StableFormKey(const ItemRef& form);
	bool ValidLocalFormID(std::uint32_t id, bool light);
	bool ValidRuleTree(const std::vector<MatchRule>& rules, std::string& error);

	struct PresetContainer
	{
		ItemRef target;
		ItemRef fallback;
		ContainerConfig config;
	};
	struct ContainerPreset
	{
		std::string origin;
		std::vector<PresetContainer> containers;
		std::string error;
	};
	ContainerPreset ParseContainerPreset(std::string_view text, std::string origin);
	// All files targeting the same reference are rejected, independent of order.
	void RejectPresetConflicts(std::vector<ContainerPreset>& files);

	enum class PresetFormKind { Container, Item, FormList, Keyword };
	struct PresetResolution
	{
		std::uint32_t formID = 0;
		std::string editorID;
		std::string error;
	};
	using PresetResolver = std::function<PresetResolution(const ItemRef&, PresetFormKind)>;
	struct PresetApplication
	{
		std::vector<ContainerConfig> configs;
		std::string error;
	};
	PresetApplication PlanPreset(const ContainerPreset& preset,
		const std::vector<ContainerConfig>& current, const PresetResolver& resolve, bool replace);
	// Complete values for review; also used as the stale-preview guard.
	std::string DescribeContainerConfig(const ContainerConfig& config);
}
