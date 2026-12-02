// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Process-lifetime configuration, loaded before module initialization.
// The Settings page edits the live values and can persist them to the same TOML file.

#include "AppConfig.h"

#include "EngineBound/ConfigLoader.h"

namespace DwemerLogistics::Core::AppConfig
{
	namespace
	{
		Engine::Config g_config;

		// deploy path: Data/SKSE/Plugins/DwemerLogistics.toml.
		// Relative to the process working directory - every SKSE plugin relies
		// on skse64_loader.exe launching with the Skyrim installation folder as
		// the current directory (there is no dedicated "Data directory" query
		// in SKSE::log, only log_directory for the Documents folder). Not
		// verifiable without the game running - see.
		constexpr auto kConfigPath = "Data/SKSE/Plugins/DwemerLogistics.toml";
	}

	void Load() { g_config = EngineBound::ConfigLoader::LoadOrDefault(kConfigPath); }

	const Engine::Config& Get() { return g_config; }

	Engine::Config& GetMutable() { return g_config; }

	bool SaveToFile() { return EngineBound::ConfigLoader::SaveToFile(kConfigPath, g_config); }
}
