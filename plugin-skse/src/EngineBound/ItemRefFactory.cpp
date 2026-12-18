// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Convert live game forms to portable item identities, preserving original plugin ownership.

#include "ItemRefFactory.h"
#include "Engine/ContainerSave.h"

#include "RE/B/BGSKeywordForm.h"
#include "RE/T/TESForm.h"

namespace DwemerLogistics::EngineBound
{
	Engine::ItemRef ToItemRef(RE::TESForm* a_form)
	{
		Engine::ItemRef item;
		if (!a_form) {
			return item;
		}

		item.formID = a_form->GetFormID();
		item.localFormID = Engine::LocalFormID(item.formID);

		const char* editorID = a_form->GetFormEditorID();
		item.editorID = editorID ? editorID : "";

		if (const auto* file = a_form->GetFile(0)) {
			item.pluginName = std::string(file->GetFilename());
		}

		item.formType = std::string(RE::FormTypeToString(a_form->GetFormType()));

		if (auto* keywordForm = a_form->As<RE::BGSKeywordForm>()) {
			keywordForm->ForEachKeyword([&item](RE::BGSKeyword* a_keyword) {
				if (a_keyword) {
					const char* keywordEditorID = a_keyword->GetFormEditorID();
					if (keywordEditorID && *keywordEditorID) {
						item.keywords.emplace_back(keywordEditorID);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}

		return item;
	}
}
