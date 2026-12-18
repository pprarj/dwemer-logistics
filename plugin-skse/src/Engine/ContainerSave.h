// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#pragma once
#include "ContainerConfig.h"
#include <functional>
#include <span>

namespace DwemerLogistics::Engine
{
	struct SavedContainer
	{
		std::uint32_t formID = 0;
		std::string editorID;
		std::string pluginName;
		ContainerConfig config;
		std::uint32_t localFormID = 0;
	};
	struct ContainerSaveResult
	{
		std::vector<SavedContainer> entries;
		std::string error;
	};
	constexpr std::uint32_t kContainerSaveVersion = 4;
	using FormIDResolver = std::function<std::uint32_t(std::uint32_t)>;
	std::vector<std::uint8_t> EncodeContainerSave(const std::vector<SavedContainer>& entries);
	ContainerSaveResult DecodeContainerSave(std::span<const std::uint8_t> data, std::uint32_t version, const FormIDResolver& resolve);
	std::uint32_t LocalFormID(std::uint32_t runtimeID);
}
