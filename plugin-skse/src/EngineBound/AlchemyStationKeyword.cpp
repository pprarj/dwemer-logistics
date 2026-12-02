// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Resolve the Alchemy Lab keyword by EditorID; fail safely when unavailable.

#include "AlchemyStationKeyword.h"

#include "RE/B/BGSKeyword.h"
#include "RE/T/TESForm.h"

namespace DwemerLogistics::EngineBound
{
	void AlchemyStationKeyword::Initialize()
	{
		// Observed on the Alchemy Lab: the furniture carries the isAlchemy keyword.
		m_keyword = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("isAlchemy");
		if (!m_keyword) {
			spdlog::warn("AlchemyStationKeyword: keyword 'isAlchemy' not found. "
						 "The panel will never show the Alchemy tab as a real-time station until this "
						 "resolves.");
		}
	}
}
