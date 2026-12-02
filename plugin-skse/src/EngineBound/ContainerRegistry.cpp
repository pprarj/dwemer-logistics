// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Registered reference identities, complete container configuration and co-save persistence.
// Resolve saved FormIDs first, then EditorID; retry unresolved loaded references by proximity.
// Persistence requires both the reference flag and an engine reference-count hold.

#include "ContainerRegistry.h"

#include "RE/B/BGSDynamicPersistenceManager.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TES.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "SKSE/SKSE.h"

#include <algorithm>
#include <format>

namespace DwemerLogistics::EngineBound
{
	namespace
	{
		// Same field access ItemRefFactory::ToItemRef uses (confirmed against
		// the real headers there) - reused here to capture the
		// rematch fallback for a container REFERENCE rather than an item.
		std::string EditorIDOf(RE::TESObjectREFR* a_container)
		{
			const char* editorID = a_container->GetFormEditorID();
			return editorID ? editorID : "";
		}

		std::string PluginNameOf(RE::TESObjectREFR* a_container)
		{
			if (const auto* file = a_container->GetFile(0)) {
				return std::string(file->GetFilename());
			}
			return "";
		}

		// FourCC-style record type, same convention
		// documents for GRUP/TES4 plugin records - just for our own co-save
		// record, not a plugin record.
		constexpr std::uint32_t MakeRecordType(char a_a, char a_b, char a_c, char a_d)
		{
			return (static_cast<std::uint32_t>(static_cast<unsigned char>(a_a)) << 24) |
			       (static_cast<std::uint32_t>(static_cast<unsigned char>(a_b)) << 16) |
			       (static_cast<std::uint32_t>(static_cast<unsigned char>(a_c)) << 8) |
			       static_cast<std::uint32_t>(static_cast<unsigned char>(a_d));
		}

		constexpr std::uint32_t kRecordType = MakeRecordType('D', 'L', 'C', 'R');
		// + (config panel): version 1 (identity
		// only - formID/editorID/pluginName) shipped before any UI could
		// ever produce a non-default Engine::ContainerConfig (
		//). Version 2 adds the full config per container. Both are
		// read to avoid silently losing every container a save already had
		// registered under version 1 the first time this build loads it -
		// see the version-1 fallback in the read loop below. Only version 2
		// is ever written from now on.
		constexpr std::uint32_t kRecordVersionNoGlobalFlag = 2;  // +
			constexpr std::uint32_t kRecordVersionIdentityOnly = 1;
		constexpr std::uint32_t kRecordVersion = 3;

		void WriteString(const SKSE::SerializationInterface* a_intfc, const std::string& a_value)
		{
			const auto length = static_cast<std::uint32_t>(a_value.size());
			a_intfc->WriteRecordData(length);
			if (length > 0) {
				a_intfc->WriteRecordData(a_value.data(), length);
			}
		}

		// false only on a truncated/corrupt record - caller must stop
		// reading the rest of this record's entries when this happens, since
		// the stream position can no longer be trusted.
		bool ReadString(SKSE::SerializationInterface* a_intfc, std::string& a_out)
		{
			std::uint32_t length = 0;
			if (a_intfc->ReadRecordData(length) != sizeof(length)) {
				return false;
			}

			a_out.clear();
			if (length > 0) {
				a_out.resize(length);
				if (a_intfc->ReadRecordData(a_out.data(), length) != length) {
					return false;
				}
			}
			return true;
		}

		// + (config panel persistence). A
		// MatchRule::formIdentity FormID is a live-lookup identity the same
		// way a registered container's own formID is - it goes through
		// ResolveFormID here, inside the raw load callback, for the same
		// reason (the remap table is only meaningful during this load
		// transaction).
		void WriteMatchRule(const SKSE::SerializationInterface* a_intfc, const Engine::MatchRule& a_rule)
		{
			a_intfc->WriteRecordData(static_cast<std::uint32_t>(a_rule.kind));
			switch (a_rule.kind) {
			case Engine::MatchRule::Kind::FormIdentity:
				a_intfc->WriteRecordData(a_rule.formIdentity.formID);
				WriteString(a_intfc, a_rule.formIdentity.editorID);
				WriteString(a_intfc, a_rule.formIdentity.pluginName);
				break;
			case Engine::MatchRule::Kind::Keyword:
				WriteString(a_intfc, a_rule.keyword);
				break;
			case Engine::MatchRule::Kind::FormType:
				WriteString(a_intfc, a_rule.formType);
				break;
			}
		}

		// false on truncation/unknown kind - same "stop reading this
		// record, its stream position can no longer be trusted" contract as
		// ReadString.
		bool ReadMatchRule(SKSE::SerializationInterface* a_intfc, Engine::MatchRule& a_out)
		{
			std::uint32_t kind = 0;
			if (a_intfc->ReadRecordData(kind) != sizeof(kind)) {
				return false;
			}

			switch (kind) {
			case static_cast<std::uint32_t>(Engine::MatchRule::Kind::FormIdentity): {
				a_out.kind = Engine::MatchRule::Kind::FormIdentity;
				std::uint32_t oldFormID = 0;
				if (a_intfc->ReadRecordData(oldFormID) != sizeof(oldFormID)) {
					return false;
				}
				std::uint32_t resolvedFormID = oldFormID;
				a_intfc->ResolveFormID(oldFormID, resolvedFormID);
				a_out.formIdentity.formID = resolvedFormID;
				return ReadString(a_intfc, a_out.formIdentity.editorID) &&
				       ReadString(a_intfc, a_out.formIdentity.pluginName);
			}
			case static_cast<std::uint32_t>(Engine::MatchRule::Kind::Keyword):
				a_out.kind = Engine::MatchRule::Kind::Keyword;
				return ReadString(a_intfc, a_out.keyword);
			case static_cast<std::uint32_t>(Engine::MatchRule::Kind::FormType):
				a_out.kind = Engine::MatchRule::Kind::FormType;
				return ReadString(a_intfc, a_out.formType);
			default:
				spdlog::error("ContainerRegistry: co-save record has an unrecognized MatchRule kind {} - "
							 "record is unreadable from this point on.",
					kind);
				return false;
			}
		}

		void WriteConfig(const SKSE::SerializationInterface* a_intfc, const Engine::ContainerConfig& a_config)
		{
			a_intfc->WriteRecordData(static_cast<std::uint32_t>(a_config.mode));
			a_intfc->WriteRecordData(a_config.priority);
			const std::uint8_t isRouter = a_config.isRouter ? 1 : 0;
			a_intfc->WriteRecordData(isRouter);
			a_intfc->WriteRecordData(a_config.routerFallbackFormID);
			WriteString(a_intfc, a_config.displayName);

			a_intfc->WriteRecordData(static_cast<std::uint32_t>(a_config.rules.size()));
			for (const auto& rule : a_config.rules) {
				WriteMatchRule(a_intfc, rule);
			}
			a_intfc->WriteRecordData(static_cast<std::uint32_t>(a_config.blacklist.size()));
			for (const auto& rule : a_config.blacklist) {
				WriteMatchRule(a_intfc, rule);
			}

			// version 3 field, appended at the end.
			const std::uint8_t globallyAvailable = a_config.globallyAvailable ? 1 : 0;
			a_intfc->WriteRecordData(globallyAvailable);
		}

		bool ReadConfig(SKSE::SerializationInterface* a_intfc, Engine::ContainerConfig& a_out, std::uint32_t a_version)
		{
			std::uint32_t mode = 0;
			if (a_intfc->ReadRecordData(mode) != sizeof(mode)) {
				return false;
			}
			a_out.mode = static_cast<Engine::ContainerMode>(mode);

			if (a_intfc->ReadRecordData(a_out.priority) != sizeof(a_out.priority)) {
				return false;
			}

			std::uint8_t isRouter = 0;
			if (a_intfc->ReadRecordData(isRouter) != sizeof(isRouter)) {
				return false;
			}
			a_out.isRouter = isRouter != 0;

			std::uint32_t oldFallback = 0;
			if (a_intfc->ReadRecordData(oldFallback) != sizeof(oldFallback)) {
				return false;
			}
			if (oldFallback != 0) {
				std::uint32_t resolvedFallback = oldFallback;
				a_intfc->ResolveFormID(oldFallback, resolvedFallback);
				a_out.routerFallbackFormID = resolvedFallback;
			} else {
				a_out.routerFallbackFormID = 0;  // 0 always means "no fallback configured" - never resolved
			}

			if (!ReadString(a_intfc, a_out.displayName)) {
				return false;
			}

			std::uint32_t ruleCount = 0;
			if (a_intfc->ReadRecordData(ruleCount) != sizeof(ruleCount)) {
				return false;
			}
			a_out.rules.clear();
			a_out.rules.reserve(ruleCount);
			for (std::uint32_t i = 0; i < ruleCount; ++i) {
				Engine::MatchRule rule;
				if (!ReadMatchRule(a_intfc, rule)) {
					return false;
				}
				a_out.rules.push_back(std::move(rule));
			}

			std::uint32_t blacklistCount = 0;
			if (a_intfc->ReadRecordData(blacklistCount) != sizeof(blacklistCount)) {
				return false;
			}
			a_out.blacklist.clear();
			a_out.blacklist.reserve(blacklistCount);
			for (std::uint32_t i = 0; i < blacklistCount; ++i) {
				Engine::MatchRule rule;
				if (!ReadMatchRule(a_intfc, rule)) {
					return false;
				}
				a_out.blacklist.push_back(std::move(rule));
			}

			// version 3 only - a version-2 record ends
			// here, and a_out.globallyAvailable keeps its default (false).
			if (a_version >= kRecordVersion) {
				std::uint8_t globallyAvailable = 0;
				if (a_intfc->ReadRecordData(globallyAvailable) != sizeof(globallyAvailable)) {
					return false;
				}
				a_out.globallyAvailable = globallyAvailable != 0;
			}

			return true;
		}
	}

	bool ContainerRegistry::Register(RE::TESObjectREFR* a_container)
	{
		if (!a_container) {
			return false;
		}

		const auto formID = a_container->GetFormID();
		if (IsRegistered(formID)) {
			return true;
		}

		// Force persistence : TESObjectREFR/TESForm expose only
		// IsPersistent, no public setter (confirmed reading TESObjectREFR.h)
		// - setting RecordFlags::kPersistent directly on the public formFlags
		// member is the documented workaround other mod authors use for this
		// exact trap.
		if (!a_container->IsPersistent()) {
			a_container->formFlags |= static_cast<std::uint32_t>(RE::TESObjectREFR::RecordFlags::kPersistent);
		}

		// The persistent flag alone did not keep global references reachable after
		// cell unload. Hold an engine reference count in addition to the flag.
		// Keep the hold across registration lifetime and release it on revert.
		if (auto* dynamicPersistence = RE::BGSDynamicPersistenceManager::GetSingleton()) {
			const bool promoted = dynamicPersistence->PromoteReference(a_container, a_container);
			if (!promoted) {
				spdlog::warn("ContainerRegistry: BGSDynamicPersistenceManager::PromoteReference failed for "
							 "container {:#010x} - it may still become unresolvable once its own cell unloads.",
					formID);
			}
		} else {
			spdlog::warn("ContainerRegistry: BGSDynamicPersistenceManager singleton not available - container "
						 "{:#010x} registered without dynamic persistence promotion.",
				formID);
		}

		RegisteredContainer entry;
		entry.formID = formID;
		entry.isPersistent = a_container->IsPersistent();
		entry.editorID = EditorIDOf(a_container);
		entry.pluginName = PluginNameOf(a_container);
		entry.config.containerFormID = formID;
		// 's config form needs a human-readable label for the
		// container it is editing and for router-fallback pickers listing
		// every OTHER registered container - GetName (not editorID, which
		// is frequently empty on placed references, and not stripped from
		// released plugins the way editorID commonly is).
		const char* name = a_container->GetName();
		entry.config.displayName = name && name[0] != '\0' ? name : std::format("formID {:#010x}", formID);

		if (!entry.isPersistent) {
			spdlog::warn("ContainerRegistry: could not force persistence on container {:#010x} - "
						 "registered as local-only: its contents will not be reachable "
						 "once its cell unloads.",
				formID);
		} else {
			spdlog::info("ContainerRegistry: registered container {:#010x} (persistent).", formID);
		}

		m_containers.push_back(std::move(entry));
		return true;
	}

	bool ContainerRegistry::Unregister(std::uint32_t a_formID)
	{
		const auto it = std::find_if(m_containers.begin(), m_containers.end(),
			[a_formID](const RegisteredContainer& c) { return c.formID == a_formID; });

		if (it == m_containers.end()) {
			return false;
		}

		m_routerGraph.RemoveFallbackEdge(a_formID);
		m_containers.erase(it);
		return true;
	}

	bool ContainerRegistry::IsRegistered(std::uint32_t a_formID) const
	{
		return std::any_of(m_containers.begin(), m_containers.end(),
			[a_formID](const RegisteredContainer& c) { return c.formID == a_formID; });
	}

	std::optional<Engine::ContainerConfig> ContainerRegistry::ConfigFor(std::uint32_t a_formID) const
	{
		const auto it = std::find_if(m_containers.begin(), m_containers.end(),
			[a_formID](const RegisteredContainer& c) { return c.formID == a_formID; });

		if (it == m_containers.end()) {
			return std::nullopt;
		}
		return it->config;
	}

	bool ContainerRegistry::SetConfig(std::uint32_t a_formID, Engine::ContainerConfig a_config)
	{
		const auto it = std::find_if(m_containers.begin(), m_containers.end(),
			[a_formID](const RegisteredContainer& c) { return c.formID == a_formID; });
		if (it == m_containers.end()) {
			return false;
		}

		a_config.containerFormID = a_formID;

		if (a_config.isRouter && a_config.routerFallbackFormID != 0) {
			// Drop this container's own previous edge first (if any) so
			// reconfiguring an existing router's fallback target is judged
			// against the rest of the graph, not against its own stale edge.
			m_routerGraph.RemoveFallbackEdge(a_formID);
			if (!m_routerGraph.TryAddFallbackEdge(a_formID, a_config.routerFallbackFormID)) {
				spdlog::warn("ContainerRegistry: rejected router config for container {:#010x} -> fallback "
							 "{:#010x}: would close a cycle among router fallback edges.",
					a_formID, a_config.routerFallbackFormID);
				if (it->config.isRouter && it->config.routerFallbackFormID != 0) {
					m_routerGraph.TryAddFallbackEdge(a_formID, it->config.routerFallbackFormID);
				}
				return false;
			}
		} else {
			m_routerGraph.RemoveFallbackEdge(a_formID);
		}

		it->config = a_config;
		spdlog::info("ContainerRegistry: config updated for container {:#010x} (priority={}, isRouter={}).",
			a_formID, a_config.priority, a_config.isRouter);
		return true;
	}

	void ContainerRegistry::SaveToCoSave(const SKSE::SerializationInterface* a_intfc) const
	{
		// Record the callback result even when zero containers were written.
		m_lastSaveCount = m_containers.size();
		m_lastSaveWroteToRecord = false;

		if (!a_intfc) {
			return;
		}

		if (!a_intfc->OpenRecord(kRecordType, kRecordVersion)) {
			spdlog::error("ContainerRegistry: failed to open co-save record - {} registered container(s) will "
						 "NOT survive this save.",
				m_containers.size());
			return;
		}

		const auto count = static_cast<std::uint32_t>(m_containers.size());
		a_intfc->WriteRecordData(count);

		for (const auto& container : m_containers) {
			a_intfc->WriteRecordData(container.formID);
			WriteString(a_intfc, container.editorID);
			WriteString(a_intfc, container.pluginName);
			WriteConfig(a_intfc, container.config);
		}

		m_lastSaveWroteToRecord = true;
		spdlog::info("ContainerRegistry: saved {} registered container(s) to co-save.", count);
	}

	std::uint32_t ContainerRegistry::CoSaveRecordType()
	{
		return kRecordType;
	}

	void ContainerRegistry::BeginCoSaveLoad()
	{
		Clear();
	}

	// called by the single load loop in plugin.cpp once per 'DLCR' record;
	// never walks the cursor itself.
	void ContainerRegistry::ReadCoSaveRecord(
		SKSE::SerializationInterface* a_intfc, std::uint32_t version, [[maybe_unused]] std::uint32_t length)
	{
		if (!a_intfc) {
			return;
		}

		{
			if (version != kRecordVersion && version != kRecordVersionNoGlobalFlag && version != kRecordVersionIdentityOnly) {
				spdlog::warn("ContainerRegistry: co-save record version {} != expected {} - skipping "
							 "(save was written by a different plugin version).",
					version, kRecordVersion);
				return;
			}

			std::uint32_t count = 0;
			if (a_intfc->ReadRecordData(count) != sizeof(count)) {
				spdlog::error("ContainerRegistry: co-save record truncated reading the container count.");
				return;
			}

			for (std::uint32_t i = 0; i < count; ++i) {
				std::uint32_t oldFormID = 0;
				std::string editorID;
				std::string pluginName;
				Engine::ContainerConfig config;

				if (a_intfc->ReadRecordData(oldFormID) != sizeof(oldFormID) ||
					!ReadString(a_intfc, editorID) ||
					!ReadString(a_intfc, pluginName)) {
					spdlog::error("ContainerRegistry: co-save record truncated after {} of {} entr{}"
								 " - remaining entries in this record are unrecoverable.",
						i, count, count == 1 ? "y" : "ies");
					break;
				}

				// version 1 records (written before any
				// UI could ever produce a non-default config) never have a
				// config payload here - a freshly-registered container
				// already gets CONTENT_MATCH/priority 0/not-a-router by
				// default (ContainerRegistry::Register), so leaving
				// `config` at its default value is correct, not a
				// workaround.
				if (version != kRecordVersionIdentityOnly && !ReadConfig(a_intfc, config, version)) {
					spdlog::error("ContainerRegistry: co-save record truncated reading config for entry {} of "
								 "{} - remaining entries in this record are unrecoverable.",
						i, count);
					break;
				}

				// ResolveFormID must happen HERE, inside the raw callback -
				// its remap table is only meaningful during this load
				// transaction. If it fails, buffer the original oldFormID
				// unchanged - the EditorID fallback in
				// ResolvePendingRestore still gets a chance to find it.
				std::uint32_t resolvedFormID = oldFormID;
				a_intfc->ResolveFormID(oldFormID, resolvedFormID);

				m_pendingRestore.push_back(PendingRestoreEntry{
					resolvedFormID, std::move(editorID), std::move(pluginName), std::move(config) });
			}

			spdlog::info("ContainerRegistry: buffered {} registered container(s) from co-save.",
				m_pendingRestore.size());
		}
	}

	void ContainerRegistry::EndCoSaveLoad()
	{
		// resolve synchronously, right
		// here, instead of relying solely on kPostLoadGame to drain
		// m_pendingRestore later. 's premise - that TESForm::LookupByID
		// might be unsafe/unready this early on a cold boot - was never
		// verified against real SKSE source, and deferring unconditionally
		// meant the entire / fallback chain (proximity scan,
		// every-frame retry) could only ever run if kPostLoadGame actually
		// fires, and fires after this callback, for every load - an
		// assumption nobody had confirmed. Resolving here as well means
		// anything this synchronous attempt cannot find still lands in
		// m_unresolvedRemembered immediately, where the existing proximity
		// scan can pick it up on the very next station visit instead of
		// waiting on an unverified event. kPostLoadGame still calls this
		// too (Core::LogisticsModule::OnPostLoadGame) - harmless no-op by
		// then, kept as defense in depth.
		ResolvePendingRestore();
	}

	void ContainerRegistry::ResolvePendingRestore()
	{
		if (m_pendingRestore.empty()) {
			return;
		}

		const auto total = m_pendingRestore.size();
		std::size_t restored = 0;
		std::size_t lost = 0;

		for (const auto& entry : m_pendingRestore) {
			RE::TESObjectREFR* resolved = RE::TESForm::LookupByID<RE::TESObjectREFR>(entry.resolvedFormID);

			if (!resolved && !entry.editorID.empty()) {
				resolved = RE::TESForm::LookupByEditorID<RE::TESObjectREFR>(entry.editorID);
				if (resolved) {
					spdlog::info("ContainerRegistry: rematched container by EditorID '{}' (plugin '{}') "
								 "after formID {:#010x} did not resolve.",
						entry.editorID, entry.pluginName, entry.resolvedFormID);
				}
			}

			if (!resolved) {
				++lost;
				spdlog::warn("ContainerRegistry: could not restore registered container (formID "
							 "{:#010x}, EditorID '{}', plugin '{}') at load time - keeping it as unresolved, "
							 "will retry by proximity scan.",
					entry.resolvedFormID, entry.editorID, entry.pluginName);
				m_unresolvedRemembered.push_back(entry);
				continue;
			}

			Register(resolved);
			// Register always resets a NEWLY
			// registered container to the CONTENT_MATCH/priority 0/
			// not-a-router default (it has no way to know the co-save had
			// something else in mind) - restore what was actually saved
			// right after, same public API the config panel itself will
			// use. A no-op for a version-1 record (entry.config is still
			// the default ContainerConfig{} in that case).
			SetConfig(resolved->GetFormID(), entry.config);
			++restored;
		}

		m_pendingRestore.clear();
		m_lastLoadResult = std::make_pair(restored, total);
		spdlog::info("ContainerRegistry: restored {} of {} registered container(s) from co-save{}.", restored,
			total, lost > 0 ? " (some could not be rematched - see TryRelocateUnresolved)" : "");
	}

	std::size_t ContainerRegistry::TryRelocateUnresolved(float a_radius)
	{
		if (m_unresolvedRemembered.empty()) {
			return 0;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* tes = RE::TES::GetSingleton();
		if (!player || !tes) {
			return 0;
		}

		std::size_t relocated = 0;

		// scan references the ENGINE already found and
		// attached near the player, rather than trying to resolve a
		// remembered formID into a pointer - see the header comment on
		// TryRelocateUnresolved for why this sidesteps the load-time
		// resolve failure entirely instead of explaining it.
		tes->ForEachReferenceInRange(player, a_radius, [&](RE::TESObjectREFR* a_ref) {
			if (!a_ref || m_unresolvedRemembered.empty()) {
				return RE::BSContainer::ForEachResult::kContinue;
			}

			const auto refFormID = a_ref->GetFormID();
			const auto match = std::find_if(m_unresolvedRemembered.begin(), m_unresolvedRemembered.end(),
				[&](const PendingRestoreEntry& a_entry) {
					if (a_entry.resolvedFormID == refFormID) {
						return true;
					}
					if (!a_entry.editorID.empty()) {
						const char* liveEditorID = a_ref->GetFormEditorID();
						return liveEditorID && a_entry.editorID == liveEditorID;
					}
					return false;
				});

			if (match != m_unresolvedRemembered.end()) {
				spdlog::info("ContainerRegistry: relocated previously-unresolved container {:#010x} by "
							 "proximity scan.",
					refFormID);
				Register(a_ref);
				// same reasoning as ResolvePendingRestore
				// - Register alone only gets this container back to
				// CONTENT_MATCH defaults, restore whatever config was
				// actually saved for it.
				SetConfig(a_ref->GetFormID(), match->config);
				m_unresolvedRemembered.erase(match);
				++relocated;
			}

			return RE::BSContainer::ForEachResult::kContinue;
		});

		if (relocated > 0 && m_lastLoadResult) {
			m_lastLoadResult = std::make_pair(m_lastLoadResult->first + relocated, m_lastLoadResult->second);
		}

		return relocated;
	}

	void ContainerRegistry::Clear()
	{
		m_containers.clear();
		m_routerGraph = Engine::RouterGraph();
		m_pendingRestore.clear();
		m_unresolvedRemembered.clear();
	}
}
