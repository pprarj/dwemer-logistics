// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Read/write the TOML configuration with toml11. Missing or malformed input
// falls back to safe defaults and logs a warning rather than blocking plugin load.

#pragma once

#include "Engine/Config.h"

#include <filesystem>

namespace DwemerLogistics::EngineBound::ConfigLoader
{
	// Never throws and never returns a config with an out-of-range value
	// (Engine::ClampToSafeRanges is always applied). If a_path does not exist
	// or fails to parse, returns Engine::Config{} (all defaults) and logs a
	// warning - a missing/broken config file must never stop the plugin from
	// loading (: a real blocker gets isolated, not turned
	// into a load failure).
	Engine::Config LoadOrDefault(const std::filesystem::path& a_path);

	// Writes a_config back to a_path (settings page - see
	// for why this replaces MCM instead of adding it). Parses
	// the existing file first and only overwrites the keys this project
	// defines, to preserve unrelated structure where toml11 allows it -
	// comments on keys the settings page itself edits are not preserved
	// (toml11 replaces the whole node on assignment). Never throws; returns
	// false and logs on any failure (missing directory, unwritable file).
	bool SaveToFile(const std::filesystem::path& a_path, const Engine::Config& a_config);
}
