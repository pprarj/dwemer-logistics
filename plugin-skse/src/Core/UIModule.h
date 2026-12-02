// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// SKSE Menu Framework panel, Settings and hotkey handling.
// Only render callbacks use ImGui; input consumes an atomic context snapshot.

#pragma once

namespace DwemerLogistics::Core::UIModule
{
	// Call once, from the kDataLoaded SKSE message handler, after
	// CraftingModule::OnDataLoaded and LogisticsModule::OnDataLoaded
	// (the panel reads their singletons on every render). No-op (logs a
	// warning) if SKSEMenuFramework::IsInstalled returns false - a
	// missing framework install must never stop the rest of the plugin
	// from working.
	void OnDataLoaded();

	// Invalidate panel caches on revert before reading newly restored state.
	void OnRevert();
}
