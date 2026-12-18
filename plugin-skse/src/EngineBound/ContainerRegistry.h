// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Registered reference identities, complete container configuration and co-save persistence.
// Resolve saved FormIDs first, then EditorID; retry unresolved loaded references by proximity.
// Persistence requires both the reference flag and an engine reference-count hold.

#pragma once

#include "Engine/ContainerConfig.h"
#include "Engine/RouterGraph.h"

#include <cstdint>
#include <optional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace RE
{
	class TESObjectREFR;
}

namespace SKSE
{
	class SerializationInterface;
}

namespace DwemerLogistics::EngineBound
{
	struct RegisteredContainer
	{
		std::uint32_t formID = 0;

		// True once RE::TESObjectREFR::IsPersistent confirmed the flag
		// took. False means the fallback in applies: local-only,
		// unreachable once its cell unloads.
		bool isPersistent = false;

		// rematch fallback, captured once at Register time
		// from the same confirmed API ItemRefFactory uses (GetFormEditorID,
		// GetFile(0)->GetFilename). May be empty - most placed container
		// references have no EditorID of their own unless one was set in
		// the CK, in which case rematch after a ResolveFormID failure is
		// not possible and is logged as such, never guessed.
		std::string editorID;
		std::string pluginName;

		Engine::ContainerConfig config;
	};

	// one co-save entry read back by LoadFromCoSave, not
	// yet resolved to a live RE::TESObjectREFR* - resolvedFormID has
	// already been through SKSE::SerializationInterface::ResolveFormID (or
	// is the original formID unchanged if that failed), everything else is
	// exactly what was written by SaveToCoSave. ResolvePendingRestore
	// consumes these later.
	struct PendingRestoreEntry
	{
		std::uint32_t resolvedFormID = 0;
		std::string editorID;
		std::string pluginName;

		// + (config panel): the full
		// mode/priority/rules/isRouter/fallback config saved alongside this
		// container's identity, so a reload restores more than just "this
		// formID is registered again with CONTENT_MATCH defaults." Any
		// FormID embedded inside a rule (MatchRule::formIdentity) or
		// routerFallbackFormID has already been through
		// SKSE::SerializationInterface::ResolveFormID at read time, same as
		// resolvedFormID above - config.containerFormID itself is stale
		// (whatever it was at save time) and gets overwritten once
		// Register/SetConfig run against the newly-resolved container.
		Engine::ContainerConfig config;
		std::uint32_t localFormID = 0;
		std::string reason;
	};

	class ContainerRegistry
	{
	public:
		// Forces persistence and adds a_container to the
		// registry. Returns false only if a_container is null. Registering
		// the same formID twice is a no-op (returns true, does not duplicate).
		bool Register(RE::TESObjectREFR* a_container);

		bool Unregister(std::uint32_t a_formID);
		bool IsRegistered(std::uint32_t a_formID) const;

		std::vector<RegisteredContainer> All() const { std::scoped_lock lock(m_mutex); return m_containers; }

		// Current ContainerConfig for a registered container (CONTENT_MATCH/
		// priority 0/not-a-router until SetConfig overrides it).
		// std::nullopt if a_formID is not registered.
		std::optional<Engine::ContainerConfig> ConfigFor(std::uint32_t a_formID) const;

		// Overrides the config for an already-registered container. Returns
		// false (config left unchanged) if a_formID is not registered, or if
		// a_config.isRouter with a_config.routerFallbackFormID != 0 would
		// close a cycle among router fallback edges (: reject at
		// configuration time, not at routing time). a_config.containerFormID
		// is overwritten with a_formID regardless of what the caller passed.
		bool SetConfig(std::uint32_t a_formID, Engine::ContainerConfig a_config, bool a_manual = true);
		bool ApplyPresetConfigs(const std::vector<Engine::ContainerConfig>& configs);
		void RetryRemembered();

		// writes {formID, editorID, pluginName} for every
		// registered container to the SKSE co-save.
		void SaveToCoSave(const SKSE::SerializationInterface* a_intfc) const;

		// Record the callback result even when zero containers were written.
			// says nothing about a save from a previous process.
		std::optional<std::size_t> LastSaveCount() const { std::scoped_lock lock(m_mutex); return m_lastSaveCount; }

		// Record write success separately from count: zero entries can still save successfully.
		std::optional<bool> LastSaveWroteToRecord() const { std::scoped_lock lock(m_mutex); return m_lastSaveWroteToRecord; }

		// reads {formID, editorID, pluginName} for every
		// registered container back from the SKSE co-save and resolves each
		// stored formID via a_intfc->ResolveFormID (must happen inside this
		// callback - ResolveFormID's remap table is only meaningful during
		// the load transaction). Clears whatever was in the registry before
		// the call (see Clear/OnRevert). (
		//): now ALSO calls ResolvePendingRestore itself before
		// returning, instead of relying solely on
		// SKSE::MessagingInterface::kPostLoadGame to drain it later - see
		// ResolvePendingRestore below for why the deferral-only
		// design was abandoned.
		//
		// split in three so ONE loop (plugin.cpp) owns the SKSE cursor and
		// dispatches by record type - this class used to run its own
		// GetNextRecordInfo loop and consumed the automaton compartment's
		// record ('DLAS') before AutomatonStash could read it.
		// BeginCoSaveLoad clears; ReadCoSaveRecord reads ONE 'DLCR' record;
		// EndCoSaveLoad resolves what was buffered (ResolvePendingRestore).
		static std::uint32_t CoSaveRecordType();
		void BeginCoSaveLoad();
		void ReadCoSaveRecord(SKSE::SerializationInterface* a_intfc, std::uint32_t version, std::uint32_t length);
		void EndCoSaveLoad();

		// (superseded by) originally deferred this
		// entirely to SKSE::MessagingInterface::kPostLoadGame, on the
		// untested assumption that TESForm::LookupByID might not be safe to
		// call synchronously inside the raw SerializationInterface load
		// callback on a cold boot. : that assumption was never verified
		// against real SKSE source, and it made the ENTIRE downstream
		// safety net (TryRelocateUnresolved's proximity scan, ; the
		// every-frame retry,) unreachable in the exact scenario where
		// kPostLoadGame does not fire, or does not fire after the raw load
		// callback, for a given load - which would explain the result
		// (0 containers restored even on a same-process reload) regardless
		// of any other bug. LoadFromCoSave now calls this directly at the
		// end of its own body (synchronous, no deferral); kPostLoadGame
		// still calls it too (Core::LogisticsModule::OnPostLoadGame) as a
		// harmless redundant second attempt - this call becomes a no-op
		// once m_pendingRestore is already empty. Looks up each buffered
		// entry's (already-resolved-by-ResolveFormID) formID via
		// TESForm::LookupByID, falling back to LookupByEditorID. Whatever
		// does NOT resolve here is moved into the "unresolved" set (see
		// TryRelocateUnresolved) instead of being discarded.
		void ResolvePendingRestore();

		// If saved-ID restoration cannot resolve a reference, inspect live references
		// the engine has already loaded near the player. Match FormID or EditorID;
		// keep unmatched entries pending instead of silently discarding them.
		std::size_t TryRelocateUnresolved(float a_radius);

		// How many previously-registered containers are still unresolved
		// (co-save had them, LookupByID/LookupByEditorID + at least one
		// TryRelocateUnresolved pass have not found them yet). Exposed for
		// the Settings UI (diagnostic).
		std::size_t UnresolvedCount() const { std::scoped_lock lock(m_mutex); return m_unresolvedRemembered.size(); }
		std::vector<PendingRestoreEntry> Unresolved() const { std::scoped_lock lock(m_mutex); return m_unresolvedRemembered; }

		// Resets to empty - called on SKSE's revert callback (new game, or
		// right before a different save is loaded) so state from a
		// previous session/save never leaks into the next one. Also drops
		// any not-yet-resolved pending/unresolved restore entries (a new
		// Revert always precedes a new Load, so leftovers from the
		// PREVIOUS save are stale by definition once this runs).
		void Clear();

		// Diagnostic for (container registration reportedly
		// not surviving a real save/reload cycle): {restored, total} from
		// the most recent ResolvePendingRestore call that actually had
		// entries to resolve, or std::nullopt if that has not happened yet
		// this process (either nothing was ever saved, or no load has
		// happened yet - the two are indistinguishable from here, which is
		// fine, both mean "nothing to report"). Exposed so the Settings UI
		// can show this without needing the raw log file.
		std::optional<std::pair<std::size_t, std::size_t>> LastLoadResult() const { std::scoped_lock lock(m_mutex); return m_lastLoadResult; }

	private:
		void RelinkFallbacks();
		mutable std::recursive_mutex m_mutex;
		std::vector<RegisteredContainer> m_containers;
		Engine::RouterGraph m_routerGraph;
		std::vector<PendingRestoreEntry> m_pendingRestore;
		std::vector<PendingRestoreEntry> m_unresolvedRemembered;
		std::optional<std::pair<std::size_t, std::size_t>> m_lastLoadResult;
		// Expose the last save result in Settings so missing callbacks and failed
		// record writes can be distinguished without requiring a log file.
		mutable std::optional<std::size_t> m_lastSaveCount;
		// true only if OpenRecord + every WriteRecordData
		// call for this save succeeded - see LastSaveWroteToRecord above.
		mutable std::optional<bool> m_lastSaveWroteToRecord;
	};
}
