// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Rebuild a pure inventory view from eligible live sources.
// Verify dynamically created potion/poison forms remain in the manager tables before reading.

#pragma once

#include "ContainerEligibility.h"
#include "ContainerRegistry.h"
#include "Engine/VirtualInventory.h"

namespace DwemerLogistics::EngineBound
{
	class VirtualInventorySync
	{
	public:
		static void Rebuild(Engine::VirtualInventory& a_inventory, const ContainerRegistry& a_registry,
			const ContainerEligibility& a_eligibility, float a_radius);
	};
}
