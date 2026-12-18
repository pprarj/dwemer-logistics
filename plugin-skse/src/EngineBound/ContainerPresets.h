// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#pragma once
#include "Engine/ContainerPreset.h"
#include <vector>

namespace DwemerLogistics::EngineBound
{
	class ContainerRegistry;
	namespace ContainerPresets
	{
		struct FileStatus { std::string origin; std::string status; };
		struct View {
			std::vector<FileStatus> files;
			std::string preview;
			std::string previewOrigin;
			std::uint64_t token = 0;
			bool busy = false;
		};
		void Initialize(ContainerRegistry* registry);
		void Revert();
		void AfterRestore();
		void Retry(bool reloadFiles = false);
		void Preview(std::string origin);
		void Confirm(std::uint64_t token);
		void CancelPreview();
		View Snapshot();
		Engine::PresetResolution Resolve(const Engine::ItemRef& key, Engine::PresetFormKind kind);
	}
}
