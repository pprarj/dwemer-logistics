// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

#include "TestFramework.h"
#include "Engine/PanelLayout.h"

using namespace DwemerLogistics::Engine;

DL_TEST(PanelLayout_FitsSupportedResolutionsAndFontScales)
{
	for (float width : { 1920.0f, 2560.0f }) {
		for (float em : { 16.0f, 24.0f, 32.0f }) {
			const auto b = WorkshopBounds(width, width * 9.0f / 16.0f, em);
			DL_CHECK(b.width <= b.maxWidth && b.height <= b.maxHeight);
			DL_CHECK(b.minWidth <= b.width && b.minHeight <= b.height);
			DL_CHECK(b.maxWidth < width && b.maxHeight < width * 9.0f / 16.0f);
		}
	}
}

DL_TEST(PanelLayout_NarrowAndShortViewportKeepsPositiveBounds)
{
	const auto b = WorkshopBounds(320.0f, 240.0f, 32.0f);
	DL_CHECK(b.minWidth <= b.maxWidth && b.minHeight <= b.maxHeight);
	DL_CHECK(b.width > 0.0f && b.height > 0.0f);
	DL_CHECK(b.width <= 320.0f && b.height <= 240.0f);
}

DL_TEST(PanelLayout_ColumnsFollowAvailableWidthAndFontSize)
{
	DL_CHECK(WorkshopUsesColumns(1000.0f, 20.0f));
	DL_CHECK(!WorkshopUsesColumns(700.0f, 20.0f));
	DL_CHECK(!WorkshopUsesColumns(1000.0f, 24.0f));
}
