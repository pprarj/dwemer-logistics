// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Plain configuration schema and safe-range clamping; no game headers.

#include "Config.h"

namespace DwemerLogistics::Engine
{
	namespace
	{
		// A production interval of zero (or negative, from a malformed TOML
		// value) would make CraftQueue::Tick produce infinitely many units per
		// call - clamp to a small positive floor instead of allowing that.
		constexpr double kMinSecondsPerUnit = 0.01;
		constexpr std::uint32_t kMinMaxItemsPerOperation = 1;
	}

	bool ClampToSafeRanges(Config& a_config)
	{
		bool unchanged = true;

		if (a_config.craftingQueue.secondsPerUnit < kMinSecondsPerUnit) {
			a_config.craftingQueue.secondsPerUnit = kMinSecondsPerUnit;
			unchanged = false;
		}

		if (a_config.containerRouting.depositRadius < 0.0f) {
			a_config.containerRouting.depositRadius = 0.0f;
			unchanged = false;
		}

		if (a_config.craftingQueue.stationRadius < 0.0f) {
			a_config.craftingQueue.stationRadius = 0.0f;
			unchanged = false;
		}

		if (a_config.safety.maxItemsPerOperation < kMinMaxItemsPerOperation) {
			a_config.safety.maxItemsPerOperation = kMinMaxItemsPerOperation;
			unchanged = false;
		}

		// a malformed TOML value could set any bit,
		// not just the 3 known modifier flags - mask it down rather than
		// let an unrecognized bit silently never match anything.
		if (a_config.craftingQueue.hotkeyOpenPanelModifiers & ~HotkeyModifier::kAll) {
			a_config.craftingQueue.hotkeyOpenPanelModifiers &= HotkeyModifier::kAll;
			unchanged = false;
		}
		if (a_config.containerRouting.hotkeyDepositModifiers & ~HotkeyModifier::kAll) {
			a_config.containerRouting.hotkeyDepositModifiers &= HotkeyModifier::kAll;
			unchanged = false;
		}
		if (a_config.containerRouting.hotkeyConfigureContainerModifiers & ~HotkeyModifier::kAll) {
			a_config.containerRouting.hotkeyConfigureContainerModifiers &= HotkeyModifier::kAll;
			unchanged = false;
		}

		if (a_config.logLevel != "trace" && a_config.logLevel != "debug" && a_config.logLevel != "info") {
			a_config.logLevel = "info";
			unchanged = false;
		}

		return unchanged;
	}
}
