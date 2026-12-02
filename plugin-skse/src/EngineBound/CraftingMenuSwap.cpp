// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Close a vanilla crafting menu only when explicitly opening this panel.
// Vanilla crafting stays usable otherwise; competing menu focus can freeze cursor input.

#include "CraftingMenuSwap.h"

#include "RE/C/CraftingMenu.h"
#include "RE/U/UI.h"

namespace DwemerLogistics::EngineBound::CraftingMenuSwap
{
	bool CloseIfOpen()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui || !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME)) {
			return false;
		}

		RE::CraftingMenu::QuitMenu();
		spdlog::info("CraftingMenuSwap: closed the vanilla Crafting Menu so the panel hotkey could take over.");
		return true;
	}
}
