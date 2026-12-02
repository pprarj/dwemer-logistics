// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for hotkey context.

#include "TestFramework.h"
#include "Engine/HotkeyContext.h"

using namespace DwemerLogistics::Engine;

namespace
{
	constexpr HotkeyAction actions[]{ HotkeyAction::kOpenPanel, HotkeyAction::kConfigureContainer,
		HotkeyAction::kDeposit, HotkeyAction::kCapture };

	HotkeyContext Gameplay()
	{
		HotkeyContext context;
		context.available = true;
		return context;
	}

	void AllRefused(const HotkeyContext& a_context, HotkeyReason a_reason)
	{
		for (const auto action : actions) DL_CHECK(DecideHotkey(action, a_context) == a_reason);
	}
}

DL_TEST(HotkeyContext_MissingSingletonOrRenderSnapshotFailsClosed)
{
	HotkeyContext context;
	context.panelOpen = context.panelFocused = context.settingsFocused = true;
	AllRefused(context, HotkeyReason::kUnavailable);
}

DL_TEST(HotkeyContext_GameplayPositiveControls)
{
	const auto context = Gameplay();
	for (const auto action : { HotkeyAction::kOpenPanel, HotkeyAction::kConfigureContainer, HotkeyAction::kDeposit }) {
		DL_CHECK(DecideHotkey(action, context) == HotkeyReason::kAllowed);
	}
	DL_CHECK(DecideHotkey(HotkeyAction::kCapture, context) == HotkeyReason::kSettingsInactive);
}

DL_TEST(HotkeyContext_ExternalMenusWinOverEveryException)
{
	// Journal/MCM, console, interactive non-pausing menus and identified modals
	// all enter through this fact, independently of the pause state.
	for (unsigned mask = 0; mask < 128; ++mask) {
		auto context = Gameplay();
		context.externalMenu = true;
		context.craftingMenu = (mask & 1) != 0;
		context.panelOpen = (mask & 2) != 0;
		context.panelFocused = (mask & 4) != 0;
		context.frameworkMainOpen = (mask & 8) != 0;
		context.frameworkBlocking = (mask & 16) != 0;
		context.settingsFocused = (mask & 32) != 0;
		context.imguiText = (mask & 64) != 0;
		AllRefused(context, HotkeyReason::kExternalMenu);
	}
}

DL_TEST(HotkeyContext_CraftingOnlyAllowsPanel)
{
	auto context = Gameplay();
	context.craftingMenu = true;
	DL_CHECK(DecideHotkey(HotkeyAction::kOpenPanel, context) == HotkeyReason::kAllowed);
	DL_CHECK(DecideHotkey(HotkeyAction::kDeposit, context) == HotkeyReason::kCraftingOnlyOpen);
	DL_CHECK(DecideHotkey(HotkeyAction::kConfigureContainer, context) == HotkeyReason::kCraftingOnlyOpen);
	context.externalMenu = true;
	AllRefused(context, HotkeyReason::kExternalMenu);
}

DL_TEST(HotkeyContext_TextWinsOverCaptureAndOwnClose)
{
	for (const bool scaleform : { false, true }) {
		auto context = Gameplay();
		context.panelOpen = context.panelFocused = context.settingsFocused = true;
		context.imguiText = !scaleform;
		context.externalText = scaleform;
		AllRefused(context, HotkeyReason::kTextInput);
	}
}

DL_TEST(HotkeyContext_OwnBlockingWindowCanClose)
{
	auto context = Gameplay();
	context.panelOpen = context.panelFocused = context.frameworkBlocking = true;
	DL_CHECK(DecideHotkey(HotkeyAction::kOpenPanel, context) == HotkeyReason::kAllowed);
	context.panelFocused = false;
	DL_CHECK(DecideHotkey(HotkeyAction::kOpenPanel, context) == HotkeyReason::kExternalFocus);
}

DL_TEST(HotkeyContext_FrameworkMainBlocksAllNormalHotkeys)
{
	auto context = Gameplay();
	context.panelOpen = context.panelFocused = context.frameworkMainOpen = context.frameworkBlocking = true;
	for (const auto action : { HotkeyAction::kOpenPanel, HotkeyAction::kConfigureContainer, HotkeyAction::kDeposit }) {
		DL_CHECK(DecideHotkey(action, context) == HotkeyReason::kFrameworkWindow);
	}
}

DL_TEST(HotkeyContext_ExplicitSettingsCaptureOnBothSurfaces)
{
	for (const bool main : { false, true }) {
		auto context = Gameplay();
		context.frameworkMainOpen = main;
		context.panelOpen = !main;
		context.frameworkBlocking = context.settingsFocused = true;
		DL_CHECK(DecideHotkey(HotkeyAction::kCapture, context) == HotkeyReason::kAllowed);
		context.settingsFocused = false;
		DL_CHECK(DecideHotkey(HotkeyAction::kCapture, context) == HotkeyReason::kSettingsInactive);
		context.externalMenu = true;
		AllRefused(context, HotkeyReason::kExternalMenu);
	}
}

DL_TEST(HotkeyContext_ExternalBlockingSMFWindow)
{
	auto context = Gameplay();
	context.frameworkBlocking = true;
	DL_CHECK(DecideHotkey(HotkeyAction::kOpenPanel, context) == HotkeyReason::kFrameworkWindow);
	DL_CHECK(DecideHotkey(HotkeyAction::kDeposit, context) == HotkeyReason::kFrameworkWindow);
}

DL_TEST(HotkeyContext_RefusalDoesNotDeferAnAction)
{
	auto context = Gameplay();
	context.externalMenu = true;
	int effects = 0;
	if (DecideHotkey(HotkeyAction::kDeposit, context) == HotkeyReason::kAllowed) ++effects;
	context.externalMenu = false;
	DL_CHECK_EQ(effects, 0);
	// A fresh physical down edge is still needed by the adapter after leaving.
	if (DecideHotkey(HotkeyAction::kDeposit, context) == HotkeyReason::kAllowed) ++effects;
	DL_CHECK_EQ(effects, 1);
}
