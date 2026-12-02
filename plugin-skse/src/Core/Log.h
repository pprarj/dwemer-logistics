// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Rotating SKSE log; retain three previous launches and apply the configured level.

#pragma once

#include <string>

namespace DwemerLogistics::Core::Log
{
	// Initializes the plugin log file and installs it as the default logger.
	// Must be called once, first thing in SKSEPluginLoad, before any spdlog::
	// call. Returns false if the SKSE log directory could not be resolved.
	bool Init();

	// Logging remains available after installation; initialize it once before SKSE::Init.
	void ApplyConfiguredLevel(const std::string& a_level);
}
