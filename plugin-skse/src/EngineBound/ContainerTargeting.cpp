// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Resolve and register the eligible container under the crosshair.

#include "ContainerTargeting.h"

#include "ContainerRegistry.h"

#include "RE/C/CrosshairPickData.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCONT.h"
#include "RE/T/TESObjectREFR.h"

#include <format>

namespace DwemerLogistics::EngineBound::ContainerTargeting
{
	CrosshairContainerResult RegisterCrosshairTarget(ContainerRegistry& a_registry)
	{
		auto* pickData = RE::CrosshairPickData::GetSingleton();
		if (!pickData) {
			return { "Nothing under your crosshair.", 0 };
		}
		//.get on the ObjectRefHandle (not a raw pointer) - same pattern
		// already confirmed compiling in StationDetector.cpp's
		// Actor::GetOccupiedFurniture use.
		auto target = pickData->GetActiveTarget().get();
		if (!target) {
			return { "Nothing under your crosshair.", 0 };
		}

		auto* baseObject = target->GetBaseObject();
		if (!baseObject || !baseObject->As<RE::TESObjectCONT>()) {
			const char* name = target->GetName();
			return { std::format("'{}' is not a container.", name && name[0] != '\0' ? name : "that"), 0 };
		}

		const char* name = target->GetName();
		const std::string displayName = name && name[0] != '\0' ? name : std::format("formID {:#010x}", target->GetFormID());
		const auto formID = target->GetFormID();

		if (a_registry.IsRegistered(formID)) {
			return { std::format("'{}' is already a registered container.", displayName), formID };
		}

		a_registry.Register(target.get());
		return {
			std::format(
				"Registered '{}' as a Dwemer Logistics container - press Refresh in the panel to include it.",
				displayName),
			formID
		};
	}
}
