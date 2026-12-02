// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Inject the three summon tomes into matching Conjuration leveled lists at runtime.
// Resolve known local FormIDs first, then EditorIDs; do not write plugin overrides.

#pragma once

namespace DwemerLogistics::EngineBound::TomeDistribution
{
	// EditorID of the BOOK record tools/build_plugin.py writes for each
	// tier's spell tome. Keep in sync with the generator by hand, same
	// caveat as AutomatonSummonWatcher's per-tier local form IDs.
	inline constexpr const char* kTomeEditorIDs[3] = {
		"DLG_AutomatonSpellTome_T1",
		"DLG_AutomatonSpellTome_T2",
		"DLG_AutomatonSpellTome_T3",
	};

	// Call once from Core::AutomatonModule::OnDataLoaded. Resolves each
	// tome and its 2 target LVLI EditorIDs; any that fail to resolve are
	// logged and skipped (- never a hard failure). Safe
	// to call at most once per process: it always appends, so calling it
	// twice would duplicate the entries.
	void InjectIntoVanillaLeveledLists();
}
