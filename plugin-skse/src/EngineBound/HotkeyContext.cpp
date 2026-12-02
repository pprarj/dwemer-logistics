// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Read engine menu/input state and combine it with the last render snapshot.

#include "HotkeyContext.h"

#include "RE/C/ControlMap.h"
#include "RE/C/Console.h"
#include "RE/C/CraftingMenu.h"
#include "RE/H/HUDMenu.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/U/UI.h"

#include <array>

namespace DwemerLogistics::EngineBound
{
	void ReadHotkeyContext(Engine::HotkeyContext& a_context)
	{
		auto* ui = RE::UI::GetSingleton();
		auto* controls = RE::ControlMap::GetSingleton();
		a_context.available = a_context.available && ui && controls && RE::PlayerCharacter::GetSingleton();
		if (!ui || !controls) return;
		a_context.externalText = controls->GetRuntimeData().textEntryCount != 0;
		a_context.craftingMenu = ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME);

		// Names verified against CommonLibSSE-NG 6.7.1 MENU_NAME declarations.
		// Explicit checks also cover menu replacers which change the original flags.
		constexpr std::array blocked{
			RE::Console::MENU_NAME, std::string_view("Journal Menu"), std::string_view("InventoryMenu"),
			std::string_view("MagicMenu"), std::string_view("MapMenu"), std::string_view("ContainerMenu"),
			std::string_view("BarterMenu"), std::string_view("Dialogue Menu"), std::string_view("Book Menu"),
			std::string_view("FavoritesMenu"), std::string_view("Sleep/Wait Menu"), std::string_view("Main Menu"),
			std::string_view("Loading Menu"), std::string_view("TweenMenu"), std::string_view("MessageBoxMenu"),
			std::string_view("Lockpicking Menu"), std::string_view("StatsMenu"), std::string_view("LevelUp Menu"),
			std::string_view("Training Menu"), std::string_view("GiftMenu"), std::string_view("RaceSex Menu"),
			std::string_view("Tutorial Menu"), std::string_view("Mod Manager Menu"),
			std::string_view("Creation Club Menu"), std::string_view("Console Native UI Menu"),
			std::string_view("Credits Menu"), std::string_view("TitleSequence Menu"),
			std::string_view("Mist Menu"), std::string_view("SafeZoneMenu")
		};
		for (const auto name : blocked) {
			if (ui->IsMenuOpen(name)) {
				a_context.externalMenu = true;
				a_context.blockingMenu = name;
				return;
			}
		}

		const auto crafting = ui->GetMenu(RE::CraftingMenu::MENU_NAME);
		const auto hud = ui->GetMenu(RE::HUDMenu::MENU_NAME);
		for (const auto& menu : ui->menuStack) {
			if (!menu || menu.get() == crafting.get() || menu.get() == hud.get()) continue;
			if (menu->menuFlags.any(RE::UI_MENU_FLAGS::kUsesMenuContext, RE::UI_MENU_FLAGS::kUsesCursor,
					RE::UI_MENU_FLAGS::kModal, RE::UI_MENU_FLAGS::kInventoryItemMenu,
					RE::UI_MENU_FLAGS::kApplicationMenu, RE::UI_MENU_FLAGS::kPausesGame)) {
				a_context.externalMenu = true;
				a_context.blockingMenu = "interactive-flags";
				return;
			}
		}
	}
}
