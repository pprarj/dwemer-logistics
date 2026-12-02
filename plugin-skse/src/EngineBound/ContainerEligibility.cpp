// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Virtual-inventory eligibility excludes merchant/prison chests, corpses
// and containers not owned by the player.

#include "ContainerEligibility.h"

#include "RE/A/Actor.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESFaction.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

namespace DwemerLogistics::EngineBound
{
	void ContainerEligibility::Build()
	{
		m_systemContainerFormIDs.clear();

		auto* dataHandler = RE::TESDataHandler::GetSingleton();
		if (!dataHandler) {
			spdlog::error("ContainerEligibility::Build: TESDataHandler singleton unavailable - merchant/"
						 "prison container exclusion will not work this session.");
			return;
		}

		std::size_t vendorCount = 0;
		std::size_t prisonCount = 0;

		for (auto* faction : dataHandler->GetFormArray<RE::TESFaction>()) {
			if (!faction) {
				continue;
			}

			if (auto* merchantContainer = faction->vendorData.merchantContainer) {
				if (m_systemContainerFormIDs.insert(merchantContainer->GetFormID()).second) {
					++vendorCount;
				}
			}

			if (auto* stolenContainer = faction->crimeData.factionStolenContainer) {
				if (m_systemContainerFormIDs.insert(stolenContainer->GetFormID()).second) {
					++prisonCount;
				}
			}

			if (auto* jailInventoryContainer = faction->crimeData.factionPlayerInventoryContainer) {
				if (m_systemContainerFormIDs.insert(jailInventoryContainer->GetFormID()).second) {
					++prisonCount;
				}
			}
		}

		spdlog::info("ContainerEligibility: catalogued {} merchant chest(s) and {} prison-system "
					 "container(s) to exclude from the Module C virtual inventory.",
			vendorCount, prisonCount);
	}

	bool ContainerEligibility::IsEligibleForVirtualInventory(RE::TESObjectREFR* a_container) const
	{
		if (!a_container) {
			return false;
		}

		if (m_systemContainerFormIDs.contains(a_container->GetFormID())) {
			return false;  // merchant chest or prison-system container
		}

		if (auto* actor = a_container->As<RE::Actor>()) {
			if (actor->IsDead()) {
				return false;  // corpse
			}
		}

		if (a_container->GetOwner()) {
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || !a_container->IsAnOwner(player, true, false)) {
				return false;  // owned by someone other than the player
			}
		}

		return true;
	}
}
