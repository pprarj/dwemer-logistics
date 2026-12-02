// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Convert live game forms to portable item identities, preserving original plugin ownership.

#pragma once

#include "Engine/ItemRef.h"

#include "RE/F/FormTypes.h"

namespace RE
{
	class TESForm;
}

namespace DwemerLogistics::EngineBound
{
	// a_form may be null (returns a default-constructed, "unknown" ItemRef).
	// Engine::ItemRef::formType is filled via CommonLibSSE-NG's own
	// RE::FormTypeToString (RE/F/FormTypes.h) - do not reimplement this
	// mapping (: prefer the library's confirmed implementation
	// over guessing string labels).
	Engine::ItemRef ToItemRef(RE::TESForm* a_form);
}
