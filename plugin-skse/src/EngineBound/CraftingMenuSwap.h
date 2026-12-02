// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Close a vanilla crafting menu only when explicitly opening this panel.
// Vanilla crafting stays usable otherwise; competing menu focus can freeze cursor input.

#pragma once

namespace DwemerLogistics::EngineBound::CraftingMenuSwap
{
	// Closes the vanilla Crafting Menu if it is currently open. Returns
	// true if it was open (and therefore closed), false if there was
	// nothing to do.
	bool CloseIfOpen();
}
