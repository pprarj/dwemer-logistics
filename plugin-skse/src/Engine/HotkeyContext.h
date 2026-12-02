// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure hotkey policy. External menus and text input take precedence over exceptions.

#pragma once

#include <string_view>

namespace DwemerLogistics::Engine
{
	enum class HotkeyAction { kOpenPanel, kConfigureContainer, kDeposit, kCapture };
	enum class HotkeyReason
	{
		kAllowed, kUnavailable, kExternalMenu, kTextInput, kSettingsInactive,
		kFrameworkWindow, kExternalFocus, kCraftingOnlyOpen
	};

	struct HotkeyContext
	{
		bool available = false;
		bool externalMenu = false;
		std::string_view blockingMenu;
		bool craftingMenu = false;
		bool externalText = false;
		bool imguiText = false;
		bool panelOpen = false;
		bool panelFocused = false;
		bool frameworkMainOpen = false;
		bool frameworkBlocking = false;
		bool settingsFocused = false;
	};

	// external contexts win over every exception, including an armed rebind.
	[[nodiscard]] inline HotkeyReason DecideHotkey(HotkeyAction a_action, const HotkeyContext& a_context)
	{
		if (!a_context.available) return HotkeyReason::kUnavailable;
		if (a_context.externalMenu) return HotkeyReason::kExternalMenu;
		if (a_context.externalText || a_context.imguiText) return HotkeyReason::kTextInput;
		if (a_action == HotkeyAction::kCapture) {
			return a_context.settingsFocused ? HotkeyReason::kAllowed : HotkeyReason::kSettingsInactive;
		}
		if (a_context.frameworkMainOpen) return HotkeyReason::kFrameworkWindow;
		if (a_context.panelOpen) {
			if (!a_context.panelFocused) return HotkeyReason::kExternalFocus;
		} else if (a_context.frameworkBlocking) {
			return HotkeyReason::kFrameworkWindow;
		}
		if (a_context.craftingMenu && a_action != HotkeyAction::kOpenPanel) {
			return HotkeyReason::kCraftingOnlyOpen;
		}
		return HotkeyReason::kAllowed;
	}

	[[nodiscard]] inline std::string_view HotkeyReasonName(HotkeyReason a_reason)
	{
		switch (a_reason) {
		case HotkeyReason::kAllowed: return "allowed";
		case HotkeyReason::kUnavailable: return "unavailable";
		case HotkeyReason::kExternalMenu: return "external-menu";
		case HotkeyReason::kTextInput: return "text-input";
		case HotkeyReason::kSettingsInactive: return "settings-inactive";
		case HotkeyReason::kFrameworkWindow: return "framework-window";
		case HotkeyReason::kExternalFocus: return "external-focus";
		case HotkeyReason::kCraftingOnlyOpen: return "crafting-only-open";
		}
		return "unknown";
	}
}
