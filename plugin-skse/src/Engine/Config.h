// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Plain configuration schema and safe-range clamping; no game headers.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DwemerLogistics::Engine
{
	// bitmask for the optional Shift/Ctrl/Alt
	// modifier a hotkey can require in addition to its base scan code.
	// Left/right variants of a modifier are treated as equivalent (either
	// one satisfies it) - matches how most games present modifier binds,
	// and there is exactly one bit per modifier regardless of side.
	namespace HotkeyModifier
	{
		constexpr std::uint32_t kNone = 0;
		constexpr std::uint32_t kShift = 1u << 0;
		constexpr std::uint32_t kCtrl = 1u << 1;
		constexpr std::uint32_t kAlt = 1u << 2;
		constexpr std::uint32_t kAll = kShift | kCtrl | kAlt;
	}

	struct CraftingQueueConfig
	{
		double secondsPerUnit = 0.35;
		bool advanceGameTime = false;
		std::uint32_t hotkeyOpenPanel = 0x23;  // "H" (DirectInput scan code)
		std::uint32_t hotkeyOpenPanelModifiers = HotkeyModifier::kNone;

		// Radius, in game units, the crafting panel searches for a nearby
		// furniture with a cataloged bench keyword (EngineBound::
		// StationDetector,). Deliberately small - this is
		// an interaction range, not a container-search range like
		// ContainerRoutingConfig::depositRadius.
		float stationRadius = 250.0f;
	};

	struct ContainerRoutingConfig
	{
		float depositRadius = 2048.0f;
		std::uint32_t hotkeyDeposit = 0x18;
		std::uint32_t hotkeyDepositModifiers = HotkeyModifier::kNone;
		std::uint32_t hotkeyConfigureContainer = 0x17;
		std::uint32_t hotkeyConfigureContainerModifiers = HotkeyModifier::kNone;
		bool moveGold = false;
	};

	struct VirtualInventoryConfig
	{
		// containers marked "global" via the (not yet
		// written) in-game UI. This vector is only the save-time fallback
		// format the TOML documents - each entry is whatever identifier the
		// UI ends up persisting (formID/editorID string), not yet defined
		// further since nothing produces a non-empty list yet.
		std::vector<std::string> globalContainers;
	};

	struct SafetyConfig
	{
		std::uint32_t maxItemsPerOperation = 500;
	};

	struct Config
	{
		CraftingQueueConfig craftingQueue;
		ContainerRoutingConfig containerRouting;
		VirtualInventoryConfig virtualInventory;
		SafetyConfig safety;
		std::string logLevel = "info";
	};

	// Clamps every field to the safe range documented above and normalizes
	// logLevel to one of "trace"/"debug"/"info" (falls back to "info" for
	// anything else). Returns true if every field was already in range and
	// nothing was changed - the caller (ConfigLoader) uses the return value
	// to decide whether a "config value out of range, clamped" warning is
	// worth logging.
	bool ClampToSafeRanges(Config& a_config);
}
