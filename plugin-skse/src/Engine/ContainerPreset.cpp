// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#include "ContainerPreset.h"
#include "RouterGraph.h"
#include <toml.hpp>
#include <algorithm>
#include <cctype>
#include <format>
#include <set>
#include <stdexcept>
#include <sstream>
#include <unordered_map>

namespace DwemerLogistics::Engine
{
	std::string StableFormKey(const ItemRef& form)
	{
		auto name = form.pluginName;
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return std::format("{}:{:06x}", name, form.localFormID);
	}
	bool ValidLocalFormID(std::uint32_t id, bool light)
	{
		return id > 0 && id <= (light ? 0xFFFu : 0xFFFFFFu);
	}
	namespace
	{
		bool Symbol(const std::string& s)
		{
			return !s.empty() && s.size() <= 256 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
				return std::isalnum(c) || c == '_';
			});
		}
		bool ItemType(const std::string& s)
		{
			return !InventoryTypeSignature(s).empty();
		}
		void Keys(const toml::value& v, std::initializer_list<std::string_view> allowed)
		{
			for (const auto& [key, _] : v.as_table()) {
				if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) throw std::runtime_error("Unknown key: " + key);
			}
		}
		ItemRef Form(const toml::value& v)
		{
			Keys(v, { "plugin", "form" });
			ItemRef result;
			result.pluginName = toml::find<std::string>(v, "plugin");
			const auto id = toml::find<std::int64_t>(v, "form");
			const auto& p = result.pluginName;
			if (p.empty() || p.size() > 256 || p.find_first_of("/\\:\r\n") != std::string::npos ||
				id <= 0 || id > 0xFFFFFF) throw std::runtime_error("Expected plugin filename and local FormID (no load-order prefix)");
			result.localFormID = static_cast<std::uint32_t>(id);
			return result;
		}
		MatchRule Rule(const toml::value& v, unsigned depth, unsigned& count)
		{
			if (depth > 8 || ++count > 4096) throw std::runtime_error("Rule limit: depth 8, 4096 nodes per file");
			Keys(v, { "kind", "value", "form", "children" });
			const auto kind = toml::find<std::string>(v, "kind");
			if (kind == "all" || kind == "any") Keys(v, {"kind", "children"});
			else if (kind == "item" || kind == "list") Keys(v, {"kind", "form"});
			else Keys(v, {"kind", "value"});
			MatchRule r;
			if (kind == "keyword") { r.kind = MatchRule::Kind::Keyword; r.keyword = toml::find<std::string>(v, "value"); }
			else if (kind == "type") { r.kind = MatchRule::Kind::FormType; r.formType = toml::find<std::string>(v, "value"); }
			else if (kind == "item" || kind == "list") {
				r.kind = kind == "item" ? MatchRule::Kind::FormIdentity : MatchRule::Kind::FormList;
				r.formIdentity = Form(toml::find(v, "form"));
			} else if (kind == "all" || kind == "any") {
				r.kind = kind == "all" ? MatchRule::Kind::All : MatchRule::Kind::Any;
				for (const auto& child : toml::find(v, "children").as_array()) r.children.push_back(Rule(child, depth + 1, count));
			} else throw std::runtime_error("Unknown rule kind: " + kind);
			return r;
		}
		bool CheckRule(const MatchRule& r, unsigned depth, unsigned& count, std::string& error)
		{
			if (static_cast<unsigned>(r.kind) > static_cast<unsigned>(MatchRule::Kind::Any)) { error = "Unknown rule kind"; return false; }
			if (depth > 8 || ++count > 4096) error = "Rule limit: depth 8, 4096 nodes";
			else if (r.kind == MatchRule::Kind::All || r.kind == MatchRule::Kind::Any) {
				if (r.children.empty()) error = "ALL/ANY groups must contain at least one rule";
				for (const auto& child : r.children) if (!CheckRule(child, depth + 1, count, error)) return false;
			} else if (r.kind == MatchRule::Kind::Keyword && !Symbol(r.keyword)) error = "Expected one keyword EditorID";
			else if (r.kind == MatchRule::Kind::FormType && !ItemType(r.formType)) error = "Unknown inventory form type";
			else if ((r.kind == MatchRule::Kind::FormIdentity || r.kind == MatchRule::Kind::FormList) &&
				!r.formIdentity.formID && (!ValidLocalFormID(r.formIdentity.localFormID, false) || r.formIdentity.pluginName.empty()))
				error = "Item/list identity is unresolved and has no stable plugin/local FormID";
			return error.empty();
		}
		bool ResolveRules(std::vector<MatchRule>& rules, const PresetResolver& resolve, std::string& error)
		{
			for (auto& r : rules) {
				if (r.kind == MatchRule::Kind::Keyword) {
					ItemRef symbol; symbol.editorID = r.keyword;
					const auto found = resolve(symbol, PresetFormKind::Keyword);
					if (!found.formID || !found.error.empty()) { error = found.error.empty() ? "Unresolved keyword" : found.error; return false; }
				}
				if (r.kind == MatchRule::Kind::FormIdentity || r.kind == MatchRule::Kind::FormList) {
					const auto found = resolve(r.formIdentity, r.kind == MatchRule::Kind::FormList ? PresetFormKind::FormList : PresetFormKind::Item);
					if (!found.error.empty() || !found.formID) { error = found.error.empty() ? "Unresolved rule form" : found.error; return false; }
					r.formIdentity.formID = found.formID; r.formIdentity.editorID = found.editorID;
				}
				if (!ResolveRules(r.children, resolve, error)) return false;
			}
			return true;
		}
		void DescribeRules(std::ostringstream& out, const std::vector<MatchRule>& rules, unsigned indent = 0)
		{
			for (const auto& r : rules) {
				out << std::string(indent, ' ');
				switch (r.kind) {
				case MatchRule::Kind::Keyword: out << "keyword " << r.keyword; break;
				case MatchRule::Kind::FormType: out << "type " << r.formType; break;
				case MatchRule::Kind::FormIdentity: out << "item " << StableFormKey(r.formIdentity) << " / " << r.formIdentity.formID << " / " << r.formIdentity.editorID; break;
				case MatchRule::Kind::FormList: out << "list " << StableFormKey(r.formIdentity) << " / " << r.formIdentity.formID << " / " << r.formIdentity.editorID; break;
				case MatchRule::Kind::All: out << "ALL"; break;
				case MatchRule::Kind::Any: out << "ANY"; break;
				}
				out << '\n'; DescribeRules(out, r.children, indent + 2);
			}
		}
	}
	bool ValidRuleTree(const std::vector<MatchRule>& rules, std::string& error)
	{
		unsigned count = 0;
		for (const auto& r : rules) if (!CheckRule(r, 0, count, error)) return false;
		return true;
	}
	ContainerPreset ParseContainerPreset(std::string_view text, std::string origin)
	{
		ContainerPreset out; out.origin = std::move(origin);
		try {
			if (text.size() > 1024 * 1024) throw std::runtime_error("File limit: 1 MiB");
			std::istringstream stream{ std::string(text) };
			const auto doc = toml::parse(stream, out.origin);
			Keys(doc, { "schema", "containers" });
			if (toml::find<int>(doc, "schema") != 1) throw std::runtime_error("Expected schema = 1");
			const auto& entries = toml::find(doc, "containers").as_array();
			if (entries.empty() || entries.size() > 256) throw std::runtime_error("Expected 1..256 containers per file");
			unsigned count = 0;
			std::set<std::string> targets;
			for (const auto& v : entries) {
				Keys(v, { "target", "name", "mode", "priority", "router", "fallback", "global", "allow", "exclude" });
				PresetContainer c; c.target = Form(toml::find(v, "target"));
				if (!targets.insert(StableFormKey(c.target)).second) throw std::runtime_error("Duplicate target within file");
				c.config.displayName = toml::find<std::string>(v, "name");
				if (c.config.displayName.empty() || c.config.displayName.size() > 1024 ||
					std::any_of(c.config.displayName.begin(), c.config.displayName.end(), [](unsigned char ch) { return ch < 32; }))
					throw std::runtime_error("Expected name of 1..1024 bytes without control characters");
				const auto mode = toml::find<std::string>(v, "mode");
				if (mode == "content") c.config.mode = ContainerMode::ContentMatch;
				else if (mode == "rules") c.config.mode = ContainerMode::RuleBased;
				else if (mode == "both") c.config.mode = ContainerMode::Both;
				else throw std::runtime_error("Mode must be content, rules or both");
				c.config.priority = toml::find<int>(v, "priority");
				c.config.isRouter = toml::find<bool>(v, "router");
				c.config.globallyAvailable = toml::find<bool>(v, "global");
				if (v.contains("fallback")) {
					if (!c.config.isRouter) throw std::runtime_error("Fallback requires router = true");
					c.fallback = Form(toml::find(v, "fallback"));
				}
				for (const auto& r : toml::find(v, "allow").as_array()) c.config.rules.push_back(Rule(r, 0, count));
				for (const auto& r : toml::find(v, "exclude").as_array()) c.config.blacklist.push_back(Rule(r, 0, count));
				std::string error;
				if (!ValidRuleTree(c.config.rules, error) || !ValidRuleTree(c.config.blacklist, error)) throw std::runtime_error(error);
				c.config.presetOrigin = out.origin; c.config.manualOverride = false;
				out.containers.push_back(std::move(c));
			}
		} catch (const std::exception& e) { out.error = e.what(); }
		return out;
	}
	void RejectPresetConflicts(std::vector<ContainerPreset>& files)
	{
		std::unordered_map<std::string, std::set<std::size_t>> owners;
		for (std::size_t i = 0; i < files.size(); ++i)
			for (const auto& c : files[i].containers) owners[StableFormKey(c.target)].insert(i);
		for (const auto& [key, indices] : owners) if (indices.size() > 1)
			for (auto i : indices) files[i].error = "Conflicting target across files: " + key;
	}
	PresetApplication PlanPreset(const ContainerPreset& preset, const std::vector<ContainerConfig>& current,
		const PresetResolver& resolve, bool replace)
	{
		PresetApplication out;
		if (!preset.error.empty()) { out.error = preset.error; return out; }
		for (const auto& entry : preset.containers) {
			const auto target = resolve(entry.target, PresetFormKind::Container);
			if (!target.error.empty() || !target.formID) { out.error = target.error.empty() ? "Unresolved target" : target.error; break; }
			const bool existing = std::any_of(current.begin(), current.end(), [&](const auto& c) { return c.containerFormID == target.formID; });
			auto c = entry.config; c.containerFormID = target.formID;
			if (entry.fallback.localFormID) {
				const auto fallback = resolve(entry.fallback, PresetFormKind::Container);
				if (!fallback.error.empty() || !fallback.formID) { out.error = fallback.error.empty() ? "Unresolved fallback" : fallback.error; break; }
				c.routerFallbackFormID = fallback.formID;
				c.routerFallbackIdentity = entry.fallback;
			}
			if (!ResolveRules(c.rules, resolve, out.error) || !ResolveRules(c.blacklist, resolve, out.error)) break;
			if (!existing || replace) out.configs.push_back(std::move(c));
		}
		auto combined = current;
		for (const auto& c : out.configs) {
			std::erase_if(combined, [&](const auto& old) { return old.containerFormID == c.containerFormID; });
			combined.push_back(c);
		}
		RouterGraph graph;
		for (const auto& c : combined) if (c.isRouter && c.routerFallbackFormID) {
			if (!std::any_of(combined.begin(), combined.end(), [&](const auto& other) { return other.containerFormID == c.routerFallbackFormID; }))
				out.error = "Fallback must be registered or included in this file";
			if (!graph.TryAddFallbackEdge(c.containerFormID, c.routerFallbackFormID)) out.error = "Fallback cycle rejected";
		}
		if (!out.error.empty()) out.configs.clear();
		return out;
	}
	std::string DescribeContainerConfig(const ContainerConfig& c)
	{
		std::ostringstream out;
		out << c.displayName << " [" << c.containerFormID << "]\nmode=" << static_cast<int>(c.mode)
			<< " priority=" << c.priority << " router=" << c.isRouter << " fallback=" << c.routerFallbackFormID
			<< " fallback identity=" << StableFormKey(c.routerFallbackIdentity)
			<< " global=" << c.globallyAvailable << "\norigin=" << c.presetOrigin << " manual=" << c.manualOverride << "\nAllow (ANY):\n";
		DescribeRules(out, c.rules); out << "Exclude (ANY):\n"; DescribeRules(out, c.blacklist);
		return out.str();
	}
}
