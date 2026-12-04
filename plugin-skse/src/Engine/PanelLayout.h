// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

#pragma once

#include <algorithm>

namespace DwemerLogistics::Engine
{
	struct PanelBounds
	{
		float width, height, minWidth, minHeight, maxWidth, maxHeight;
	};

	inline PanelBounds WorkshopBounds(float a_workWidth, float a_workHeight, float a_fontSize)
	{
		const float em = (std::max)(1.0f, a_fontSize);
		const float width = (std::max)(1.0f, a_workWidth - 2.0f * em);
		const float height = (std::max)(1.0f, a_workHeight - 2.0f * em);
		return { (std::min)(64.0f * em, width), (std::min)(42.0f * em, height),
			(std::min)(28.0f * em, width), (std::min)(24.0f * em, height), width, height };
	}

	inline bool WorkshopUsesColumns(float a_contentWidth, float a_fontSize)
	{
		return a_contentWidth >= 48.0f * (std::max)(1.0f, a_fontSize);
	}
}
