// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Registered reference identities, complete container configuration and co-save persistence.
// Resolve saved FormIDs first, then EditorID; retry unresolved loaded references by proximity.
// Persistence requires both the reference flag and an engine reference-count hold.

#include "ContainerRegistry.h"
#include "Engine/ContainerSave.h"
#include "Engine/ContainerPreset.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESObjectCONT.h"
#include "ContainerPresets.h"

#include "RE/B/BGSDynamicPersistenceManager.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TES.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "SKSE/SKSE.h"

#include <algorithm>
#include <format>
#include <unordered_set>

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
		bool SamePlugin(const std::string& saved, RE::TESObjectREFR* live)
		{
			Engine::ItemRef a, b; a.pluginName = saved; b.pluginName = PluginNameOf(live);
			return Engine::StableFormKey(a) == Engine::StableFormKey(b);
		}
		bool FitsRecord(const std::vector<RegisteredContainer>& live, const std::vector<PendingRestoreEntry>& pending,
			const std::vector<PendingRestoreEntry>& unresolved)
		{
			std::vector<Engine::SavedContainer> entries;
			for (const auto& c : live) entries.push_back({c.formID, c.editorID, c.pluginName, c.config, Engine::LocalFormID(c.formID)});
			for (const auto* list : {&pending, &unresolved}) for (const auto& c : *list) entries.push_back({c.resolvedFormID,c.editorID,c.pluginName,c.config,c.localFormID});
			// During restore a live entry can still exist in the input buffer. Count
			// its proposed configuration once, before the buffer is drained.
			std::vector<Engine::SavedContainer> unique;
			std::unordered_set<std::string> identities;
			for (const auto& e : entries) {
				Engine::ItemRef identity; identity.pluginName = e.pluginName; identity.localFormID = e.localFormID;
				const auto key = !e.pluginName.empty() && e.localFormID ? Engine::StableFormKey(identity) :
					std::format("runtime:{}:{}:{}", e.formID, e.localFormID, e.editorID);
				if (identities.insert(key).second) unique.push_back(e);
			}
			return unique.size() <= 4096 && Engine::EncodeContainerSave(unique).size() <= 16 * 1024 * 1024;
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
	}

	bool ContainerRegistry::Register(RE::TESObjectREFR* a_container)
	{
		std::scoped_lock lock(m_mutex);
		if (!a_container || !a_container->GetBaseObject() ||
			!a_container->GetBaseObject()->As<RE::TESObjectCONT>()) {
			return false;
		}

		const auto formID = a_container->GetFormID();
		if (IsRegistered(formID)) {
			return true;
		}
		if (m_containers.size() >= 4096) return false;

		RegisteredContainer entry;
		entry.formID = formID;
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

		auto proposed = m_containers; proposed.push_back(entry);
		if (!FitsRecord(proposed, m_pendingRestore, m_unresolvedRemembered)) return false;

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


		entry.isPersistent = a_container->IsPersistent();
		if (!entry.isPersistent) {
			spdlog::warn("ContainerRegistry: could not force persistence on container {:#010x} - "
						 "registered as local-only: its contents will not be reachable "
						 "once its cell unloads.",
				formID);
		} else {
			spdlog::info("ContainerRegistry: registered container {:#010x} (persistent).", formID);
		}

		m_containers.push_back(std::move(entry));
		RelinkFallbacks();
		return true;
	}

	bool ContainerRegistry::Unregister(std::uint32_t a_formID)
	{
		std::scoped_lock lock(m_mutex);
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
		std::scoped_lock lock(m_mutex);
		return std::any_of(m_containers.begin(), m_containers.end(),
			[a_formID](const RegisteredContainer& c) { return c.formID == a_formID; });
	}

	std::optional<Engine::ContainerConfig> ContainerRegistry::ConfigFor(std::uint32_t a_formID) const
	{
		std::scoped_lock lock(m_mutex);
		const auto it = std::find_if(m_containers.begin(), m_containers.end(),
			[a_formID](const RegisteredContainer& c) { return c.formID == a_formID; });

		if (it == m_containers.end()) {
			return std::nullopt;
		}
		return it->config;
	}

	bool ContainerRegistry::SetConfig(std::uint32_t a_formID, Engine::ContainerConfig a_config, bool a_manual)
	{
		std::scoped_lock lock(m_mutex);
		const auto it = std::find_if(m_containers.begin(), m_containers.end(),
			[a_formID](const RegisteredContainer& c) { return c.formID == a_formID; });
		if (it == m_containers.end()) {
			return false;
		}

		std::string validationError;
		if (!Engine::ValidRuleTree(a_config.rules, validationError) || !Engine::ValidRuleTree(a_config.blacklist, validationError)) {
			spdlog::warn("ContainerRegistry: invalid rules: {}", validationError);
			return false;
		}
		a_config.containerFormID = a_formID;
		if (a_manual) a_config.manualOverride = true;
		if (!a_manual && !a_config.routerFallbackFormID && a_config.routerFallbackIdentity.localFormID) {
			a_config.routerFallbackFormID = ContainerPresets::Resolve(a_config.routerFallbackIdentity, Engine::PresetFormKind::Container).formID;
		}
		if (a_config.routerFallbackFormID) {
			for (const auto& c : m_containers) if (c.formID == a_config.routerFallbackFormID) {
				a_config.routerFallbackIdentity.pluginName = c.pluginName;
				a_config.routerFallbackIdentity.localFormID = Engine::LocalFormID(c.formID);
			}
		} else if (!a_config.isRouter) a_config.routerFallbackIdentity = {};
		auto proposed = m_containers;
		for (auto& c : proposed) if (c.formID == a_formID) c.config = a_config;
		if (!FitsRecord(proposed, m_pendingRestore, m_unresolvedRemembered)) return false;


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

	void ContainerRegistry::RelinkFallbacks()
	{
		const auto snapshot = m_containers;
		for (const auto& router : snapshot) {
			if (!router.config.isRouter || router.config.routerFallbackFormID || !router.config.routerFallbackIdentity.localFormID) continue;
			for (const auto& target : snapshot) {
				Engine::ItemRef key; key.pluginName = target.pluginName; key.localFormID = Engine::LocalFormID(target.formID);
				if (Engine::StableFormKey(key) != Engine::StableFormKey(router.config.routerFallbackIdentity)) continue;
				auto config = router.config; config.routerFallbackFormID = target.formID;
				SetConfig(router.formID, std::move(config), false);
				break;
			}
		}
	}

	bool ContainerRegistry::ApplyPresetConfigs(const std::vector<Engine::ContainerConfig>& configs)
	{
		std::scoped_lock lock(m_mutex);
		// Validate the final graph, not transient edge order while replacing routers.
		auto combined = m_containers;
		std::vector<RE::TESObjectREFR*> refs;
		for (const auto& config : configs) {
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(config.containerFormID);
			std::string error;
			if (!ref || !ref->GetBaseObject() || !ref->GetBaseObject()->As<RE::TESObjectCONT>() ||
				!Engine::ValidRuleTree(config.rules, error) || !Engine::ValidRuleTree(config.blacklist, error)) return false;
			refs.push_back(ref);
			std::erase_if(combined, [&](const auto& c) { return c.formID == config.containerFormID; });
			RegisteredContainer entry; entry.formID = config.containerFormID; entry.config = config;
			entry.pluginName = PluginNameOf(ref); entry.editorID = EditorIDOf(ref);
			combined.push_back(std::move(entry));
		}
		Engine::RouterGraph graph;
		if (!FitsRecord(combined, m_pendingRestore, m_unresolvedRemembered)) return false;
		for (const auto& c : combined) if (c.config.isRouter && c.config.routerFallbackFormID &&
			!graph.TryAddFallbackEdge(c.formID, c.config.routerFallbackFormID)) return false;
		for (auto* ref : refs) Register(ref);
		for (const auto& config : configs) for (auto& c : m_containers) if (c.formID == config.containerFormID) c.config = config;
		m_routerGraph = std::move(graph);
		spdlog::info("ContainerPresets: committed {} complete configuration(s), no inventory mutation", configs.size());
		return true;
	}

	void ContainerRegistry::RetryRemembered()
	{
		std::scoped_lock lock(m_mutex);
		m_pendingRestore.insert(m_pendingRestore.end(), m_unresolvedRemembered.begin(), m_unresolvedRemembered.end());
		m_unresolvedRemembered.clear();
		ResolvePendingRestore();
	}

	void ContainerRegistry::SaveToCoSave(const SKSE::SerializationInterface* a_intfc) const
	{
		std::scoped_lock lock(m_mutex);
		std::vector<Engine::SavedContainer> entries;
		for (const auto& c : m_containers) entries.push_back({c.formID, c.editorID, c.pluginName, c.config, Engine::LocalFormID(c.formID)});
		for (const auto& e : m_unresolvedRemembered) entries.push_back({e.resolvedFormID, e.editorID, e.pluginName, e.config, e.localFormID});
		for (const auto& e : m_pendingRestore) entries.push_back({e.resolvedFormID, e.editorID, e.pluginName, e.config, e.localFormID});
		m_lastSaveCount = entries.size(); m_lastSaveWroteToRecord = false;
		if (!a_intfc) return;
		const auto bytes = Engine::EncodeContainerSave(entries);
		m_lastSaveWroteToRecord = a_intfc->OpenRecord(kRecordType, Engine::kContainerSaveVersion) &&
			a_intfc->WriteRecordData(bytes.data(), static_cast<std::uint32_t>(bytes.size()));
		spdlog::info("ContainerRegistry: co-save v{} entries={} bytes={} written={}", Engine::kContainerSaveVersion,
			entries.size(), bytes.size(), *m_lastSaveWroteToRecord);
	}

	std::uint32_t ContainerRegistry::CoSaveRecordType()
	{
		return kRecordType;
	}

	void ContainerRegistry::BeginCoSaveLoad()
	{
		std::scoped_lock lock(m_mutex);
		Clear();
	}

	// called by the single load loop in plugin.cpp once per 'DLCR' record;
	// never walks the cursor itself.
	void ContainerRegistry::ReadCoSaveRecord(SKSE::SerializationInterface* a_intfc, std::uint32_t version, std::uint32_t length)
	{
		std::scoped_lock lock(m_mutex);
		if (!a_intfc || length > 16 * 1024 * 1024) return;
		std::vector<std::uint8_t> bytes(length);
		if (a_intfc->ReadRecordData(bytes.data(), length) != length) {
			spdlog::error("ContainerRegistry: truncated co-save payload"); return;
		}
		const auto record = Engine::DecodeContainerSave(bytes, version, [a_intfc](std::uint32_t old) {
			std::uint32_t resolved = 0; return a_intfc->ResolveFormID(old, resolved) ? resolved : 0;
		});
		if (!record.error.empty()) { spdlog::error("ContainerRegistry: unreadable co-save: {}", record.error); return; }
		for (const auto& e : record.entries) m_pendingRestore.push_back({e.formID, e.editorID, e.pluginName, e.config, e.localFormID});
		spdlog::info("ContainerRegistry: buffered {} entries from co-save v{}", record.entries.size(), version);
	}

	void ContainerRegistry::EndCoSaveLoad()
	{
		std::scoped_lock lock(m_mutex);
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
		std::scoped_lock lock(m_mutex);
		if (m_pendingRestore.empty()) {
			return;
		}

		const auto total = m_pendingRestore.size();
		std::size_t restored = 0;
		std::size_t lost = 0;

		for (const auto& entry : m_pendingRestore) {
			std::string reason = "Saved reference is not available; configuration retained.";
			RE::TESObjectREFR* resolved = entry.resolvedFormID ? RE::TESForm::LookupByID<RE::TESObjectREFR>(entry.resolvedFormID) : nullptr;
			if (!resolved && entry.localFormID && !entry.pluginName.empty()) {
				const auto found = ContainerPresets::Resolve(Engine::ItemRef{.pluginName=entry.pluginName, .localFormID=entry.localFormID}, Engine::PresetFormKind::Container);
				if (!found.error.empty()) reason = found.error;
				if (found.formID) resolved = RE::TESForm::LookupByID<RE::TESObjectREFR>(found.formID);
			}

			if (!resolved && !entry.editorID.empty()) {
				resolved = RE::TESForm::LookupByEditorID<RE::TESObjectREFR>(entry.editorID);
				if (resolved) {
					spdlog::info("ContainerRegistry: rematched container by EditorID '{}' (plugin '{}') "
								 "after formID {:#010x} did not resolve.",
						entry.editorID, entry.pluginName, entry.resolvedFormID);
				}
			}

			if (!resolved || !resolved->GetBaseObject() || !resolved->GetBaseObject()->As<RE::TESObjectCONT>()) {
				++lost;
				spdlog::warn("ContainerRegistry: could not restore registered container (formID "
							 "{:#010x}, EditorID '{}', plugin '{}') at load time - keeping it as unresolved, "
							 "will retry by proximity scan.",
					entry.resolvedFormID, entry.editorID, entry.pluginName);
				auto pending = entry; pending.reason = reason; m_unresolvedRemembered.push_back(std::move(pending));
				continue;
			}
			if (!entry.pluginName.empty() && !SamePlugin(entry.pluginName, resolved)) {
				auto pending = entry; pending.reason = "EditorID rematch belongs to another plugin."; m_unresolvedRemembered.push_back(std::move(pending)); ++lost; continue;
			}

			const bool wasRegistered = IsRegistered(resolved->GetFormID());
			Register(resolved);
			// Register always resets a NEWLY
			// registered container to the CONTENT_MATCH/priority 0/
			// not-a-router default (it has no way to know the co-save had
			// something else in mind) - restore what was actually saved
			// right after, same public API the config panel itself will
			// use. A no-op for a version-1 record (entry.config is still
			// the default ContainerConfig{} in that case).
			if (!SetConfig(resolved->GetFormID(), entry.config, false)) {
				if (!wasRegistered) Unregister(resolved->GetFormID());
				auto pending = entry; pending.reason = "Saved configuration rejected: invalid rules or fallback cycle."; m_unresolvedRemembered.push_back(std::move(pending)); ++lost; continue;
			}
			++restored;
		}

		m_pendingRestore.clear();
		m_lastLoadResult = std::make_pair(restored, total);
		spdlog::info("ContainerRegistry: restored {} of {} registered container(s) from co-save{}.", restored,
			total, lost > 0 ? " (some could not be rematched - see TryRelocateUnresolved)" : "");
	}

	std::size_t ContainerRegistry::TryRelocateUnresolved(float a_radius)
	{
		std::scoped_lock lock(m_mutex);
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
					if (!a_entry.pluginName.empty() && a_entry.localFormID) {
						Engine::ItemRef saved, live;
						saved.pluginName = a_entry.pluginName; saved.localFormID = a_entry.localFormID;
						live.pluginName = PluginNameOf(a_ref); live.localFormID = Engine::LocalFormID(refFormID);
						if (Engine::StableFormKey(saved) == Engine::StableFormKey(live)) return true;
						if (!SamePlugin(a_entry.pluginName, a_ref)) return false;
					}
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
				if (!Register(a_ref)) return RE::BSContainer::ForEachResult::kContinue;
				// same reasoning as ResolvePendingRestore
				// - Register alone only gets this container back to
				// CONTENT_MATCH defaults, restore whatever config was
				// actually saved for it.
				if (!SetConfig(a_ref->GetFormID(), match->config, false)) { Unregister(a_ref->GetFormID()); return RE::BSContainer::ForEachResult::kContinue; }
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
		std::scoped_lock lock(m_mutex);
		m_containers.clear();
		m_routerGraph = Engine::RouterGraph();
		m_pendingRestore.clear();
		m_unresolvedRemembered.clear();
	}
}
