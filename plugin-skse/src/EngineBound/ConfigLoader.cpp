// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Read/write the TOML configuration with toml11. Missing or malformed input
// falls back to safe defaults and logs a warning rather than blocking plugin load.

#include "ConfigLoader.h"

#include <toml.hpp>

#include <fstream>

namespace DwemerLogistics::EngineBound::ConfigLoader
{
	namespace
	{
		template <class T>
		T FindOr(const toml::value& a_root, std::string_view a_section, std::string_view a_key, T a_default)
		{
			if (!a_root.is_table()) {
				return a_default;
			}
			const auto& tbl = a_root.as_table();
			const auto sectionIt = tbl.find(std::string(a_section));
			if (sectionIt == tbl.end() || !sectionIt->second.is_table()) {
				return a_default;
			}
			return toml::find_or<T>(sectionIt->second, std::string(a_key), a_default);
		}
	}

	Engine::Config LoadOrDefault(const std::filesystem::path& a_path)
	{
		Engine::Config config;

		try {
			const auto result = toml::try_parse(a_path.string());
			if (result.is_err()) {
				spdlog::warn("ConfigLoader: could not parse '{}' - using built-in defaults.", a_path.string());
				return config;
			}

			const auto& root = result.unwrap();

			config.craftingQueue.secondsPerUnit = FindOr(root, "crafting_queue", "seconds_per_unit",
				config.craftingQueue.secondsPerUnit);
			config.craftingQueue.advanceGameTime = FindOr(root, "crafting_queue", "advance_game_time",
				config.craftingQueue.advanceGameTime);
			config.craftingQueue.hotkeyOpenPanel = FindOr<std::uint32_t>(root, "crafting_queue", "hotkey_open_panel",
				config.craftingQueue.hotkeyOpenPanel);
			config.craftingQueue.hotkeyOpenPanelModifiers = FindOr<std::uint32_t>(root, "crafting_queue",
				"hotkey_open_panel_modifiers", config.craftingQueue.hotkeyOpenPanelModifiers);
			config.craftingQueue.stationRadius = FindOr(root, "crafting_queue", "station_radius",
				config.craftingQueue.stationRadius);

			config.containerRouting.depositRadius = FindOr(root, "container_routing", "deposit_radius",
				config.containerRouting.depositRadius);
			config.containerRouting.hotkeyDeposit = FindOr<std::uint32_t>(root, "container_routing", "hotkey_deposit",
				config.containerRouting.hotkeyDeposit);
			config.containerRouting.hotkeyDepositModifiers = FindOr<std::uint32_t>(root, "container_routing",
				"hotkey_deposit_modifiers", config.containerRouting.hotkeyDepositModifiers);
			config.containerRouting.hotkeyConfigureContainer = FindOr<std::uint32_t>(root, "container_routing",
				"hotkey_configure_container", config.containerRouting.hotkeyConfigureContainer);
			config.containerRouting.hotkeyConfigureContainerModifiers = FindOr<std::uint32_t>(root, "container_routing",
				"hotkey_configure_container_modifiers", config.containerRouting.hotkeyConfigureContainerModifiers);
			config.containerRouting.moveGold = FindOr(root, "container_routing", "move_gold",
				config.containerRouting.moveGold);

			config.virtualInventory.globalContainers = FindOr(root, "virtual_inventory", "global_containers",
				config.virtualInventory.globalContainers);

			config.safety.maxItemsPerOperation = FindOr<std::uint32_t>(root, "safety", "max_items_per_operation",
				config.safety.maxItemsPerOperation);

			config.logLevel = FindOr(root, "logging", "level", config.logLevel);
		} catch (const std::exception& e) {
			spdlog::warn("ConfigLoader: exception while parsing '{}' ({}) - using built-in defaults.",
				a_path.string(), e.what());
			config = Engine::Config{};
		}

		if (!Engine::ClampToSafeRanges(config)) {
			spdlog::warn("ConfigLoader: one or more values in '{}' were out of range and have been clamped "
						 "to a safe default.",
				a_path.string());
		}

		return config;
	}

	bool SaveToFile(const std::filesystem::path& a_path, const Engine::Config& a_config)
	{
		try {
			toml::value root = toml::table{};
			if (auto parsed = toml::try_parse(a_path.string()); parsed.is_ok()) {
				root = parsed.unwrap();
			}

			root["crafting_queue"]["seconds_per_unit"] = a_config.craftingQueue.secondsPerUnit;
			root["crafting_queue"]["advance_game_time"] = a_config.craftingQueue.advanceGameTime;
			root["crafting_queue"]["hotkey_open_panel"] = a_config.craftingQueue.hotkeyOpenPanel;
			root["crafting_queue"]["hotkey_open_panel_modifiers"] = a_config.craftingQueue.hotkeyOpenPanelModifiers;
			root["crafting_queue"]["station_radius"] = a_config.craftingQueue.stationRadius;

			root["container_routing"]["deposit_radius"] = a_config.containerRouting.depositRadius;
			root["container_routing"]["hotkey_deposit"] = a_config.containerRouting.hotkeyDeposit;
			root["container_routing"]["hotkey_deposit_modifiers"] = a_config.containerRouting.hotkeyDepositModifiers;
			root["container_routing"]["hotkey_configure_container"] = a_config.containerRouting.hotkeyConfigureContainer;
			root["container_routing"]["hotkey_configure_container_modifiers"] =
				a_config.containerRouting.hotkeyConfigureContainerModifiers;
			root["container_routing"]["move_gold"] = a_config.containerRouting.moveGold;

			// virtual_inventory.global_containers intentionally untouched -
			// no UI writes it yet (still needs the
			// container-configuration panel,).

			root["safety"]["max_items_per_operation"] = a_config.safety.maxItemsPerOperation;

			root["logging"]["level"] = a_config.logLevel;

			std::ofstream file(a_path, std::ios::trunc);
			if (!file) {
				spdlog::error("ConfigLoader::SaveToFile: could not open '{}' for writing.", a_path.string());
				return false;
			}
			file << toml::format(root);
			return true;
		} catch (const std::exception& e) {
			spdlog::error("ConfigLoader::SaveToFile: exception writing '{}' ({}).", a_path.string(), e.what());
			return false;
		}
	}
}
