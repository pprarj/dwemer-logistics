// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#include "ContainerPresets.h"
#include "ContainerRegistry.h"
#include "Engine/ContainerSave.h"
#include "RE/B/BGSListForm.h"
#include "RE/B/BGSKeyword.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESObjectCONT.h"
#include "RE/T/TESBoundObject.h"
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <algorithm>

namespace DwemerLogistics::EngineBound::ContainerPresets
{
	namespace
	{
		ContainerRegistry* g_registry = nullptr;
		std::mutex g_mutex;
		std::mutex g_dataMutex;
		View g_view;
		std::vector<Engine::ContainerPreset> g_files;  // game task context only
		std::uint64_t g_epoch = 0, g_token = 0;
		bool g_ready = false, g_loaded = false;
		std::string g_expectedState;
		const std::filesystem::path kFolder = "Data/SKSE/Plugins/DwemerLogistics/Presets";

		std::vector<Engine::ContainerConfig> Configs()
		{
			std::vector<Engine::ContainerConfig> out;
			for (const auto& c : g_registry->All()) out.push_back(c.config);
			std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.containerFormID < b.containerFormID; });
			return out;
		}
		std::string State(const std::vector<Engine::ContainerConfig>& configs)
		{
			std::vector<Engine::SavedContainer> entries;
			for (const auto& c : configs) entries.push_back({c.containerFormID, "", "", c, 0});
			const auto bytes = Engine::EncodeContainerSave(entries);
			return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
		}
		void LoadFiles()
		{
			g_files.clear(); g_loaded = false;
			if (!std::filesystem::exists(kFolder)) { g_loaded = true; return; }
			std::vector<std::filesystem::path> paths;
			for (const auto& e : std::filesystem::directory_iterator(kFolder))
				if (e.is_regular_file() && e.path().extension() == ".toml") paths.push_back(e.path());
			std::sort(paths.begin(), paths.end());
			if (paths.size() > 128) throw std::runtime_error("Preset file limit: 128");
			for (const auto& path : paths) {
				Engine::ContainerPreset file; file.origin = path.filename().string();
				if (std::filesystem::file_size(path) > 1024 * 1024) file.error = "File exceeds 1 MiB";
				else {
					std::ifstream in(path, std::ios::binary);
					if (!in) file.error = "Cannot read preset file";
					else { std::ostringstream text; text << in.rdbuf(); file = Engine::ParseContainerPreset(text.str(), file.origin); }
				}
				g_files.push_back(std::move(file));
			}
			Engine::RejectPresetConflicts(g_files);
			g_loaded = true;
		}
		void Defaults()
		{
			if (!g_registry || !g_ready) return;
			if (!g_loaded) LoadFiles();
			g_registry->RetryRemembered();
			std::vector<FileStatus> statuses;
			for (const auto& file : g_files) {
				const auto plan = Engine::PlanPreset(file, Configs(), Resolve, false);
				std::string status;
				if (!plan.error.empty()) status = "Pending / rejected: " + plan.error;
				else if (plan.configs.empty()) status = "Saved configuration preserved; use Preview to reapply.";
				else if (g_registry->ApplyPresetConfigs(plan.configs)) status = "Applied defaults to " + std::to_string(plan.configs.size()) + " new container(s).";
				else status = "Pending: reference or configuration changed before application.";
				spdlog::info("ContainerPresets: {} - {}", file.origin, status);
				statuses.push_back({file.origin, status});
			}
			std::scoped_lock lock(g_mutex); g_view.files = std::move(statuses);
		}
		template <class F> void Request(F action)
		{
			std::uint64_t epoch;
			{ std::scoped_lock lock(g_mutex); if (g_view.busy) return; g_view.busy = true; epoch = g_epoch; }
			auto* tasks = SKSE::GetTaskInterface();
			if (!tasks) { std::scoped_lock lock(g_mutex); g_view.busy = false; return; }
			tasks->AddTask([epoch, action]() {
				std::scoped_lock dataLock(g_dataMutex);
				{ std::scoped_lock lock(g_mutex); if (epoch != g_epoch) return; }
				try { action(); }
				catch (const std::exception& e) {
					spdlog::error("ContainerPresets: {}", e.what());
					std::scoped_lock lock(g_mutex); g_view.files = {{"Presets", std::string("Error: ") + e.what()}};
				}
				std::scoped_lock lock(g_mutex); if (epoch == g_epoch) g_view.busy = false;
			});
		}
	}
	Engine::PresetResolution Resolve(const Engine::ItemRef& key, Engine::PresetFormKind kind)
	{
		if (kind == Engine::PresetFormKind::Keyword) {
			auto* keyword = key.editorID.empty() ? nullptr : RE::TESForm::LookupByEditorID<RE::BGSKeyword>(key.editorID);
			if (!keyword) return {0, "", "Keyword unavailable: " + key.editorID};
			return {keyword->GetFormID(), key.editorID, ""};
		}
		auto* data = RE::TESDataHandler::GetSingleton();
		const auto* file = data ? data->LookupModByName(key.pluginName) : nullptr;
		if (!file || file->compileIndex == 0xFF) return {0, "", "Plugin unavailable: " + key.pluginName};
		if (!Engine::ValidLocalFormID(key.localFormID, file->IsLight())) return {0, "", "Invalid local FormID: " + Engine::StableFormKey(key)};
		auto* form = data->LookupForm(key.localFormID, key.pluginName);
		if (!form) return {0, "", "Reference/form not resolved: " + Engine::StableFormKey(key)};
		if (kind == Engine::PresetFormKind::Container) {
			auto* ref = form->As<RE::TESObjectREFR>();
			if (!ref || !ref->GetBaseObject() || !ref->GetBaseObject()->As<RE::TESObjectCONT>()) return {0, "", "Expected placed container REFR, not CONT/ACTI: " + Engine::StableFormKey(key)};
		} else if (kind == Engine::PresetFormKind::FormList && !form->As<RE::BGSListForm>()) return {0, "", "Expected FormList: " + Engine::StableFormKey(key)};
		else if (kind == Engine::PresetFormKind::Item && !form->As<RE::TESBoundObject>()) return {0, "", "Expected item/base form: " + Engine::StableFormKey(key)};
		const auto* editor = form->GetFormEditorID();
		return {form->GetFormID(), editor ? editor : "", ""};
	}
	void Initialize(ContainerRegistry* registry) { std::scoped_lock lock(g_dataMutex); g_registry = registry; }
	void Revert()
	{
		std::scoped_lock dataLock(g_dataMutex);
		std::scoped_lock lock(g_mutex); ++g_epoch; g_view = {}; g_ready = false; g_loaded = false; g_expectedState.clear();
	}
	void AfterRestore() { { std::scoped_lock lock(g_dataMutex); g_ready = true; } Retry(); }
	void Retry(bool reloadFiles)
	{
		Request([reloadFiles]() { if (reloadFiles) { g_loaded = false; std::scoped_lock lock(g_mutex); g_view.preview.clear(); g_view.token = 0; } Defaults(); });
	}
	void Preview(std::string origin)
	{
		Request([origin = std::move(origin)]() {
			if (!g_ready || !g_registry) return;
			const auto current = Configs();
			for (const auto& file : g_files) if (file.origin == origin) {
				const auto plan = Engine::PlanPreset(file, current, Resolve, true);
				std::string text = plan.error;
				if (text.empty()) for (const auto& c : plan.configs) {
					text += "BEFORE:\n";
					const auto found = std::find_if(current.begin(), current.end(), [&](const auto& old) { return old.containerFormID == c.containerFormID; });
					text += found == current.end() ? "(not registered)\n" : Engine::DescribeContainerConfig(*found);
					text += "AFTER:\n" + Engine::DescribeContainerConfig(c) + "\n";
				}
				g_expectedState = State(current);
				std::scoped_lock lock(g_mutex); g_view.preview = text; g_view.previewOrigin = origin;
				g_view.token = plan.error.empty() ? ++g_token : 0; return;
			}
		});
	}
	void Confirm(std::uint64_t token)
	{
		Request([token]() {
			std::string origin;
			{ std::scoped_lock lock(g_mutex); if (!token || token != g_view.token) return; origin = g_view.previewOrigin; g_view.token = 0; }
			if (State(Configs()) != g_expectedState) { std::scoped_lock lock(g_mutex); g_view.preview = "Configuration changed. Preview again before applying."; return; }
			for (const auto& file : g_files) if (file.origin == origin) {
				const auto plan = Engine::PlanPreset(file, Configs(), Resolve, true);
				const bool applied = plan.error.empty() && g_registry->ApplyPresetConfigs(plan.configs);
				std::scoped_lock lock(g_mutex); g_view.preview = applied ? "Preset reapplied." : "Not applied: " + plan.error;
				spdlog::info("ContainerPresets: explicit reapply {} applied={}", origin, applied); break;
			}
		});
	}
	View Snapshot() { std::scoped_lock lock(g_mutex); return g_view; }
	void CancelPreview() { std::scoped_lock lock(g_mutex); g_view.preview.clear(); g_view.token = 0; }
}
