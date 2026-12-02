// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Tier 1/2 persistent personal compartment, separate from registered routing targets.
// Spawn lazily and restore its identity from its own co-save record.

#include "AutomatonStash.h"

#include "ContainerInventory.h"

#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESContainerChangedEvent.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCONT.h"
#include "RE/T/TESObjectREFR.h"

#include "SKSE/SKSE.h"

namespace DwemerLogistics::EngineBound
{
	namespace
	{
		// Local form ID of the stash CONT, always the record right after the
		// 3 tiers' 9 records (tools/build_plugin.py: FIRST_OBJECT_ID=0x800,
		// 3 records/tier x 3 tiers = 9, so the stash lands at 0x800+9).
		// Keep in sync with the generator by hand, same caveat as
		// AutomatonSummonWatcher's per-tier local form IDs.
		constexpr std::uint32_t kStashLocalFormID = 0x809;
		constexpr const char* kStashEditorID = "DLG_AutomatonStash";
		constexpr const char* kPluginFileName = "DwemerLogistics.esl";

		// FourCC, distinct from ContainerRegistry's 'DLCR' - a separate
		// small record within the same co-save (SKSE::SerializationInterface
		// allows multiple record types per save, SetUniqueID is already
		// process-wide via plugin.cpp, no second call needed here).
		constexpr std::uint32_t MakeRecordType(char a_a, char a_b, char a_c, char a_d)
		{
			return (static_cast<std::uint32_t>(static_cast<unsigned char>(a_a)) << 24) |
			       (static_cast<std::uint32_t>(static_cast<unsigned char>(a_b)) << 16) |
			       (static_cast<std::uint32_t>(static_cast<unsigned char>(a_c)) << 8) |
			       static_cast<std::uint32_t>(static_cast<unsigned char>(a_d));
		}
		constexpr std::uint32_t kRecordType = MakeRecordType('D', 'L', 'A', 'S');
		constexpr std::uint32_t kRecordVersion = 1;
	}

	void AutomatonStash::Initialize()
	{
		auto* dataHandler = RE::TESDataHandler::GetSingleton();
		m_stashBaseObject =
			dataHandler ? dataHandler->LookupForm<RE::TESObjectCONT>(kStashLocalFormID, kPluginFileName) : nullptr;

		if (!m_stashBaseObject) {
			// Fallback, same reasoning as 's MGEF resolution.
			m_stashBaseObject = RE::TESForm::LookupByEditorID<RE::TESObjectCONT>(kStashEditorID);
		}

		if (m_stashBaseObject) {
			spdlog::info("AutomatonStash: resolved '{}' - the Tier 1/2 automaton compartment is available.",
				kStashEditorID);
		} else {
			spdlog::warn("AutomatonStash: could not resolve '{}' (local form ID {:#05x} in '{}', then EditorID) - "
						 "the automaton's compartment will not be available until this resolves.",
				kStashEditorID, kStashLocalFormID, kPluginFileName);
		}
	}

	RE::TESObjectREFR* AutomatonStash::EnsureExists(RE::TESObjectREFR* a_near)
	{
		if (!a_near || !m_stashBaseObject) {
			return nullptr;
		}

		if (m_stashFormID != 0) {
			if (auto* existing = RE::TESForm::LookupByID<RE::TESObjectREFR>(m_stashFormID)) {
				// Idempotent: also re-hides a compartment created by a save
				// from before Disable was added here.
				existing->Disable();
				return existing;
			}
			// Reference existed this playthrough but is not resolvable right
			// now (its cell may simply not be loaded) - do NOT spawn a
			// second one on top of it; the caller should try again once the
			// player is somewhere that cell can load, same "not found
			// nearby yet" story ContainerRegistry already tells for
			// player-registered containers.
			spdlog::warn("AutomatonStash: previously-created compartment (formID {:#010x}) is not resolvable "
						 "right now - not spawning a duplicate. It should become reachable again once its own "
						 "cell is loaded.",
				m_stashFormID);
			return nullptr;
		}

		auto spawned = a_near->PlaceObjectAtMe(m_stashBaseObject, true);
		if (!spawned) {
			spdlog::error("AutomatonStash: PlaceObjectAtMe failed - no compartment created.");
			return nullptr;
		}

		// The compartment is never meant to be a physical object the player
		// stumbles across in the world (it is reached ONLY through the
		// automaton's panel / OpenCompartmentMenu, +) - Disable hides
		// it (no mesh, no collision, nothing left floating at the spot it
		// was first created) while leaving its container functions
		// (AddItem/RemoveItem/ActivateRef, all used by this class) fully
		// working, the same "invisible storage" technique other Skyrim mods
		// use for off-screen containers.
		spawned->Disable();

		m_stashFormID = spawned->GetFormID();
		spdlog::info("AutomatonStash: created the automaton's compartment (formID {:#010x}, hidden).", m_stashFormID);
		return spawned.get();
	}

	float AutomatonStash::CurrentWeight() const
	{
		if (m_stashFormID == 0) {
			return 0.0f;
		}
		auto* stashRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(m_stashFormID);
		if (!stashRef) {
			return 0.0f;
		}

		float total = 0.0f;
		EnumerateContainerContents(stashRef, [&total](RE::TESBoundObject* a_object, std::uint32_t a_count) {
			total += a_object->GetWeight() * static_cast<float>(a_count);
		});
		return total;
	}

	bool AutomatonStash::OpenCompartmentMenu(RE::PlayerCharacter* a_player)
	{
		if (!a_player) {
			return false;
		}
		auto* stashRef = EnsureExists(a_player);
		if (!stashRef) {
			return false;
		}
		// a_arg2=0, a_object=nullptr, a_count=1, a_defaultProcessingOnly=false
		// - same call shape a normal "activate this container" does, just
		// issued directly instead of through world proximity.
		return stashRef->ActivateRef(a_player, 0, nullptr, 1, false);
	}

	void AutomatonStash::SaveToCoSave(SKSE::SerializationInterface* a_intfc) const
	{
		if (!a_intfc) {
			return;
		}
		if (!a_intfc->OpenRecord(kRecordType, kRecordVersion)) {
			spdlog::error("AutomatonStash: OpenRecord failed - the compartment's identity will NOT survive a reload.");
			return;
		}
		a_intfc->WriteRecordData(m_stashFormID);
		spdlog::info("AutomatonStash: wrote compartment formID {:#010x} to co-save.", m_stashFormID);
	}

	std::uint32_t AutomatonStash::CoSaveRecordType()
	{
		return kRecordType;
	}

	void AutomatonStash::BeginCoSaveLoad()
	{
		m_stashFormID = 0;
		m_loadSawRecord = false;
	}

	// called by the single load loop in plugin.cpp once per 'DLAS' record;
	// never walks the cursor itself.
	void AutomatonStash::ReadCoSaveRecord(
		SKSE::SerializationInterface* a_intfc, std::uint32_t version, [[maybe_unused]] std::uint32_t length)
	{
		if (!a_intfc) {
			return;
		}
		m_loadSawRecord = true;

		if (version != kRecordVersion) {
			spdlog::warn("AutomatonStash: co-save record version {} != expected {} - skipping (save was "
						 "written by a different plugin version).",
				version, kRecordVersion);
			return;
		}

		std::uint32_t oldFormID = 0;
		if (a_intfc->ReadRecordData(oldFormID) != sizeof(oldFormID)) {
			spdlog::error("AutomatonStash: co-save record truncated reading the compartment's formID.");
			return;
		}
		if (oldFormID == 0) {
			spdlog::info("AutomatonStash: co-save record holds formID 0 (no compartment had been created yet).");
			return;
		}

		std::uint32_t resolvedFormID = oldFormID;
		const bool resolved = a_intfc->ResolveFormID(oldFormID, resolvedFormID);
		m_stashFormID = resolvedFormID;
		spdlog::info("AutomatonStash: restored compartment formID {:#010x} from co-save (saved as {:#010x}, "
					 "ResolveFormID {}).",
			m_stashFormID, oldFormID, resolved ? "ok" : "returned false - kept the saved value");
	}

	void AutomatonStash::EndCoSaveLoad()
	{
		if (!m_loadSawRecord) {
			spdlog::info("AutomatonStash: this save has no compartment co-save record ('DLAS') - a new "
						 "compartment will be created the first time it is opened.");
		}
	}

	RE::BSEventNotifyControl AutomatonStash::ProcessEvent(
		const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*)
	{
		if (!a_event || m_stashFormID == 0 || a_event->itemCount <= 0) {
			return RE::BSEventNotifyControl::kContinue;
		}
		const bool entered = a_event->newContainer == m_stashFormID;
		const bool left = a_event->oldContainer == m_stashFormID;
		if (!entered && !left) {
			return RE::BSEventNotifyControl::kContinue;
		}
		const auto* form = RE::TESForm::LookupByID(a_event->baseObj);
		const char* name = form ? form->GetName() : "";
		spdlog::info("AutomatonStash: item {:#010x} '{}' x{} {} the compartment {:#010x} ({} {:#010x}).",
			a_event->baseObj, name, a_event->itemCount, entered ? "entered" : "left", m_stashFormID,
			entered ? "from" : "to", entered ? a_event->oldContainer : a_event->newContainer);
		return RE::BSEventNotifyControl::kContinue;
	}

	void AutomatonStash::OnRevert()
	{
		m_stashFormID = 0;
	}
}
