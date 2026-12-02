// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Resolve and register the eligible container under the crosshair.

#pragma once

#include <cstdint>
#include <string>

namespace DwemerLogistics::EngineBound
{
	class ContainerRegistry;

	namespace ContainerTargeting
	{
		// aiming at a container + a hotkey should open its
		// config form (mode/priority/whitelist/isRouter/fallback) - the
		// caller (Core::UIModule) needs to know WHICH container to open the
		// form for, not just a log line. containerFormID is 0 whenever no
		// real container was resolved (nothing under the crosshair, or the
		// target is not a RE::TESObjectCONT) - the caller should not open
		// the config panel in that case.
		struct CrosshairContainerResult
		{
			std::string message;
			std::uint32_t containerFormID = 0;
		};

		// Resolves RE::CrosshairPickData::GetSingleton->GetActiveTarget
		// and, if it is a container (base object is RE::TESObjectCONT -
		// chests, sacks, barrels, safes; excludes actors/corpses, which is
		// EngineBound::ContainerEligibility's separate concern at virtual-
		// inventory-build time, not registration time), registers it with
		// a_registry (a no-op if already registered). Never throws -
		// message always describes what happened (nothing under the
		// crosshair, not a container, already registered, or newly
		// registered); containerFormID is set whenever a real container was
		// found, whether or not it needed registering.
		CrosshairContainerResult RegisterCrosshairTarget(ContainerRegistry& a_registry);
	}
}
