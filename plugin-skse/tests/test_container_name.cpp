// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// Pure-rule test suite for container name.

#include "TestFramework.h"
#include "Engine/ContainerName.h"

using namespace DwemerLogistics::Engine;

DL_TEST(ContainerName_EmptyOrWhitespaceRestoresReferenceDefault)
{
	DL_CHECK_EQ(ResolveContainerName("", "Barrel"), "Barrel");
	DL_CHECK_EQ(ResolveContainerName(" \t\r\n\f\v ", "Barrel"), "Barrel");
	DL_CHECK_EQ(ResolveContainerName(" ", "Container 0xff000123"), "Container 0xff000123");
}

DL_TEST(ContainerName_TrimsEdgesAndPreservesInternalSpaces)
{
	DL_CHECK_EQ(ResolveContainerName("  Smithing  supplies \t", "Barrel"), "Smithing  supplies");
}

DL_TEST(ContainerName_ImguiMarkersAndPercentRemainLiteral)
{
	DL_CHECK_EQ(ResolveContainerName("  Herbs##A###B %s 100% ", "Barrel"), "Herbs##A###B %s 100%");
}

DL_TEST(ContainerName_PreservesUtf8AndLongExistingNames)
{
	const std::string utf8 = "Po\xc3\xa7\xc3\xb5" "es \xe9\x89\x84";
	DL_CHECK_EQ(ResolveContainerName(" " + utf8 + " ", "Barrel"), utf8);
	const std::string longName(600, 'x');
	DL_CHECK_EQ(ResolveContainerName(longName, "Barrel"), longName);
}
