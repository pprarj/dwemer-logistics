// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Resolve the Alchemy Lab keyword by EditorID; fail safely when unavailable.

#pragma once

namespace RE
{
	class BGSKeyword;
}

namespace DwemerLogistics::EngineBound
{
	class AlchemyStationKeyword
	{
	public:
		// Resolves the keyword by EditorID. Call once, at or after
		// kDataLoaded. A failed resolve is logged and leaves Get
		// returning nullptr - StationDetector::IsAtAlchemyLab already
		// treats a null keyword as "never matches", never a crash.
		void Initialize();

		RE::BGSKeyword* Get() const { return m_keyword; }

	private:
		RE::BGSKeyword* m_keyword = nullptr;
	};
}
