// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#pragma once
#include "Engine/ContainerConfig.h"
namespace DwemerLogistics::EngineBound
{
	// Fresh per routing operation, outside render. Script-added list members
	// are enumerated again on the next action; no cross-action membership cache.
	Engine::FormListMatcher BuildFormListMatcher(const std::vector<const Engine::ContainerConfig*>& configs);
}
