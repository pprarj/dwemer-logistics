// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Process-lifetime configuration, loaded before module initialization.
// The Settings page edits the live values and can persist them to the same TOML file.

#pragma once

#include "Engine/Config.h"

namespace DwemerLogistics::Core::AppConfig
{
	// Reads Data/SKSE/Plugins/DwemerLogistics.toml relative to the Skyrim
	// installation (resolved via SKSE::log::log_directory's sibling data
	// path - see AppConfig.cpp). Never fails: falls back to Engine::Config{}
	// defaults and logs a warning if the file is missing or malformed.
	void Load();

	const Engine::Config& Get();

	// Non-const access for the settings page (Core::UIModule) to edit live -
	// callers are responsible for calling Engine::ClampToSafeRanges after
	// editing (the settings page does this before every write, same rule
	// ConfigLoader already applies when reading from disk).
	Engine::Config& GetMutable();

	// Persist the current live Settings values; a failed write returns false and logs.
	bool SaveToFile();
}
