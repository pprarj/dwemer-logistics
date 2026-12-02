// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Handwritten SKSE metadata retaining the Address Library format 5 flag.

#include "REL/Relocation.h"
#include "SKSE/SKSE.h"

namespace
{
    inline constexpr auto kStructCompatibility = static_cast<SKSE::StructCompatibility>(
        static_cast<std::uint32_t>(SKSE::StructCompatibility::Independent) |
        static_cast<std::uint32_t>(SKSE::PluginVersionData::kVersionIndependentEx_AddressLibraryV5));
}

// The version numbers come from project(... VERSION...) in CMakeLists.txt.
SKSEPluginInfo(
    .Version = REL::Version{ DWEMERLOGISTICS_VERSION_MAJOR, DWEMERLOGISTICS_VERSION_MINOR, DWEMERLOGISTICS_VERSION_PATCH, 0 },
    .Name = "DwemerLogistics"sv,
    .Author = "Awrawra"sv,
    .SupportEmail = ""sv,
    .StructCompatibility = kStructCompatibility,
    .RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary,
    .MinimumSKSEVersion = REL::Version{ 0, 0, 0, 0 })
