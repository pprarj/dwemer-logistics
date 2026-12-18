// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#include "ContainerSave.h"
#include <limits>
#include <stdexcept>

namespace DwemerLogistics::Engine
{
	std::uint32_t LocalFormID(std::uint32_t id) { return id & (id >> 24 == 0xFE ? 0xFFFu : 0xFFFFFFu); }
	namespace
	{
		struct Writer
		{
			std::vector<std::uint8_t> bytes;
			void Number(std::uint32_t n, unsigned size = 4) { for (unsigned i = 0; i < size; ++i) bytes.push_back(static_cast<std::uint8_t>(n >> (8 * i))); }
			void Text(const std::string& s) { Number(static_cast<std::uint32_t>(s.size())); bytes.insert(bytes.end(), s.begin(), s.end()); }
			void Rule(const MatchRule& r) {
				Number(static_cast<std::uint32_t>(r.kind));
				switch (r.kind) {
				case MatchRule::Kind::FormIdentity:
				case MatchRule::Kind::FormList:
					Number(r.formIdentity.formID); Text(r.formIdentity.editorID); Text(r.formIdentity.pluginName); Number(r.formIdentity.localFormID); break;
				case MatchRule::Kind::Keyword: Text(r.keyword); break;
				case MatchRule::Kind::FormType: Text(r.formType); break;
				case MatchRule::Kind::All:
				case MatchRule::Kind::Any: Rules(r.children); break;
				}
			}
			void Rules(const std::vector<MatchRule>& rules) { Number(static_cast<std::uint32_t>(rules.size())); for (const auto& r : rules) Rule(r); }
		};
		struct Reader
		{
			std::span<const std::uint8_t> bytes;
			std::size_t pos = 0;
			std::uint32_t version;
			const FormIDResolver& resolve;
			unsigned nodes = 0;
			std::uint32_t Number(unsigned size = 4) {
				if (bytes.size() - pos < size) throw std::runtime_error("Truncated container record");
				std::uint32_t n = 0; for (unsigned i = 0; i < size; ++i) n |= std::uint32_t(bytes[pos++]) << (8 * i); return n;
			}
			std::uint32_t ID() { const auto id = Number(); return id ? resolve(id) : 0; }
			std::string Text() {
				const auto size = Number();
				if (size > 65536 || size > bytes.size() - pos) throw std::runtime_error("Invalid container string length");
				std::string s(reinterpret_cast<const char*>(bytes.data() + pos), size); pos += size; return s;
			}
			MatchRule Rule(unsigned depth) {
				if (depth > 8 || ++nodes > 4096) throw std::runtime_error("Rule tree limit exceeded");
				const auto kind = Number();
				if (kind > static_cast<unsigned>(version >= 4 ? MatchRule::Kind::Any : MatchRule::Kind::FormType)) throw std::runtime_error("Unknown rule kind");
				MatchRule r; r.kind = static_cast<MatchRule::Kind>(kind);
				switch (r.kind) {
				case MatchRule::Kind::FormIdentity:
				case MatchRule::Kind::FormList: {
					const auto old = Number(); r.formIdentity.formID = old ? resolve(old) : 0;
					r.formIdentity.editorID = Text(); r.formIdentity.pluginName = Text();
					r.formIdentity.localFormID = version >= 4 ? Number() : LocalFormID(old); break;
				}
				case MatchRule::Kind::Keyword: r.keyword = Text(); break;
				case MatchRule::Kind::FormType: r.formType = Text(); break;
				case MatchRule::Kind::All:
				case MatchRule::Kind::Any: r.children = Rules(depth + 1); break;
				}
				return r;
			}
			std::vector<MatchRule> Rules(unsigned depth = 0) {
				const auto count = Number(); if (count > 4096) throw std::runtime_error("Rule count limit exceeded");
				std::vector<MatchRule> rules; for (unsigned i = 0; i < count; ++i) rules.push_back(Rule(depth)); return rules;
			}
		};
	}
	std::vector<std::uint8_t> EncodeContainerSave(const std::vector<SavedContainer>& entries)
	{
		Writer out; out.Number(static_cast<std::uint32_t>(entries.size()));
		for (const auto& entry : entries) {
			const auto& c = entry.config;
			out.Number(entry.formID); out.Text(entry.editorID); out.Text(entry.pluginName);
			out.Number(static_cast<std::uint32_t>(c.mode)); out.Number(static_cast<std::uint32_t>(c.priority));
			out.Number(c.isRouter, 1); out.Number(c.routerFallbackFormID); out.Text(c.displayName);
			out.Rules(c.rules); out.Rules(c.blacklist); out.Number(c.globallyAvailable, 1);
			out.Text(c.presetOrigin); out.Number(c.manualOverride, 1); out.Number(entry.localFormID);
			out.Text(c.routerFallbackIdentity.pluginName); out.Number(c.routerFallbackIdentity.localFormID);
		}
		return std::move(out.bytes);
	}
	ContainerSaveResult DecodeContainerSave(std::span<const std::uint8_t> data, std::uint32_t version, const FormIDResolver& resolve)
	{
		ContainerSaveResult out;
		try {
			if (version < 1 || version > 4 || data.size() > 16 * 1024 * 1024) throw std::runtime_error("Unsupported container record version/size");
			Reader in{ data, 0, version, resolve };
			std::vector<std::uint32_t> oldTargets, oldFallbacks;
			const auto count = in.Number(); if (count > 4096) throw std::runtime_error("Container count limit exceeded");
			for (unsigned i = 0; i < count; ++i) {
				in.nodes = 0;
				SavedContainer e; const auto old = in.Number(); e.formID = old ? resolve(old) : 0;
				oldTargets.push_back(old); oldFallbacks.push_back(0);
				e.editorID = in.Text(); e.pluginName = in.Text(); e.localFormID = LocalFormID(old);
				auto& c = e.config;
				c.containerFormID = e.formID;
				if (version >= 2) {
					const auto mode = in.Number(); if (mode > 2) throw std::runtime_error("Invalid container mode");
					c.mode = static_cast<ContainerMode>(mode); c.priority = static_cast<std::int32_t>(in.Number());
					c.isRouter = in.Number(1) != 0; const auto fallback = in.Number(); oldFallbacks.back() = fallback;
					c.routerFallbackFormID = fallback ? resolve(fallback) : 0; c.displayName = in.Text();
					c.rules = in.Rules(); in.nodes = 0; c.blacklist = in.Rules();
					if (version >= 3) c.globallyAvailable = in.Number(1) != 0;
					if (version >= 4) { c.presetOrigin = in.Text(); c.manualOverride = in.Number(1) != 0; e.localFormID = in.Number(); }
					if (version >= 4) { c.routerFallbackIdentity.pluginName = in.Text(); c.routerFallbackIdentity.localFormID = in.Number(); }
				}
				out.entries.push_back(std::move(e));
			}
			if (version < 4) for (std::size_t i = 0; i < out.entries.size(); ++i) if (oldFallbacks[i]) {
				for (std::size_t j = 0; j < oldTargets.size(); ++j) if (oldTargets[j] == oldFallbacks[i]) {
					auto& key = out.entries[i].config.routerFallbackIdentity;
					key.pluginName = out.entries[j].pluginName; key.localFormID = out.entries[j].localFormID; break;
				}
			}
			if (in.pos != data.size()) throw std::runtime_error("Unexpected trailing container data");
		} catch (const std::exception& e) { out.error = e.what(); out.entries.clear(); }
		return out;
	}
}
