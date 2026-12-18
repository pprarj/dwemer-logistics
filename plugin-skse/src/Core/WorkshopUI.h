// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

#pragma once

#include "Engine/PanelLayout.h"
#include "SKSEMenuFramework.h"

#include <algorithm>
#include <array>

namespace DwemerLogistics::Core::WorkshopUI
{
	inline const ImGuiMCP::ImVec4 kBrass{ 0.81f, 0.72f, 0.48f, 1.0f };
	inline const ImGuiMCP::ImVec4 kText{ 0.93f, 0.91f, 0.87f, 1.0f };
	inline const ImGuiMCP::ImVec4 kMuted{ 0.71f, 0.74f, 0.69f, 1.0f };
	inline const ImGuiMCP::ImVec4 kCoal{ 0.098f, 0.11f, 0.11f, 1.0f };
	inline const ImGuiMCP::ImVec4 kPanel{ 0.133f, 0.149f, 0.149f, 1.0f };
	inline const ImGuiMCP::ImVec4 kField{ 0.078f, 0.094f, 0.094f, 1.0f };
	inline const ImGuiMCP::ImVec4 kLine{ 0.255f, 0.282f, 0.247f, 1.0f };
	inline const ImGuiMCP::ImVec4 kActive{ 0.22f, 0.224f, 0.173f, 1.0f };

	inline float Em() { return (std::max)(1.0f, ImGuiMCP::GetFontSize()); }

	// The wrappers resolve exports at runtime. Refuse the new drawing path rather
	// than calling a missing function in an older framework installation.
	inline bool HasRequiredExports()
	{
		constexpr const char* names[] = {
			"igPushStyleColor_Vec4", "igPopStyleColor", "igPushStyleVar_Float", "igPushStyleVar_Vec2",
			"igPopStyleVar", "igBeginChild_Str", "igEndChild", "igBeginTable", "igEndTable",
			"igTableNextColumn", "igGetContentRegionAvail", "igGetFontSize", "igIsItemClicked", "igCalcTextSize",
			"igSetNextWindowSizeConstraints", "igSetNextWindowPos", "igSetNextWindowBgAlpha",
			"igCollapsingHeader_TreeNodeFlags", "igPushTextWrapPos", "igPopTextWrapPos",
			"igGetFrameHeightWithSpacing", "igAlignTextToFramePadding", "igNewLine", "igTableSetupColumn", "igGetWindowHeight", "igIndent", "igUnindent",
			"igBeginTabBar", "igEndTabBar", "igBeginTabItem", "igEndTabItem"
		};
		for (const auto* name : names) {
			if (!GetMenuFrameworkFunction<void*>(name)) return false;
		}
		return true;
	}

	class Theme
	{
	public:
		Theme()
		{
			using namespace ImGuiMCP;
			struct Color { ImGuiCol id; ImVec4 value; };
			const Color colors[] = {
				{ ImGuiCol_Text, kText }, { ImGuiCol_TextDisabled, kMuted },
				{ ImGuiCol_WindowBg, kCoal }, { ImGuiCol_ChildBg, kPanel }, { ImGuiCol_PopupBg, kCoal },
				{ ImGuiCol_Border, kLine }, { ImGuiCol_Separator, kLine },
				{ ImGuiCol_FrameBg, kField }, { ImGuiCol_FrameBgHovered, kActive }, { ImGuiCol_FrameBgActive, kActive },
				{ ImGuiCol_TitleBg, kCoal }, { ImGuiCol_TitleBgActive, kPanel },
				{ ImGuiCol_Button, kPanel }, { ImGuiCol_ButtonHovered, kActive }, { ImGuiCol_ButtonActive, kLine },
				{ ImGuiCol_Header, kActive }, { ImGuiCol_HeaderHovered, kLine }, { ImGuiCol_HeaderActive, kActive },
				{ ImGuiCol_CheckMark, kBrass }, { ImGuiCol_SliderGrab, kBrass }, { ImGuiCol_SliderGrabActive, kBrass },
				{ ImGuiCol_ScrollbarBg, kCoal }, { ImGuiCol_ScrollbarGrab, kLine }, { ImGuiCol_ScrollbarGrabHovered, kMuted }
			};
			for (const auto& color : colors) PushStyleColor(color.id, color.value);
			m_colors = static_cast<int>(std::size(colors));
			const float em = Em();
			PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
			PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em, em * 0.8f));
			PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(em * 0.65f, em * 0.4f));
			PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(em * 0.8f, em * 0.6f));
			PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(em * 0.65f, em * 0.4f));
			PushStyleVar(ImGuiStyleVar_WindowRounding, em * 0.2f);
			PushStyleVar(ImGuiStyleVar_FrameRounding, em * 0.15f);
			PushStyleVar(ImGuiStyleVar_ChildRounding, em * 0.15f);
		}
		~Theme() { ImGuiMCP::PopStyleVar(8); ImGuiMCP::PopStyleColor(m_colors); }
		Theme(const Theme&) = delete;
		Theme& operator=(const Theme&) = delete;
	private:
		int m_colors = 0;
	};

	class Region
	{
	public:
		Region(const char* a_id, float a_height, bool a_border = true)
		{
			ImGuiMCP::BeginChild(a_id, ImGuiMCP::ImVec2(0.0f, (std::max)(1.0f, a_height)),
				ImGuiMCP::ImGuiChildFlags_AlwaysUseWindowPadding |
				(a_border ? ImGuiMCP::ImGuiChildFlags_Border : 0));
			ImGuiMCP::PushTextWrapPos(0.0f);
		}
		// BeginChild always needs EndChild, including when its content is clipped.
		~Region() { ImGuiMCP::PopTextWrapPos(); ImGuiMCP::EndChild(); }
		Region(const Region&) = delete;
		Region& operator=(const Region&) = delete;
	};

	class Window
	{
	public:
		explicit Window(const char* a_title) : m_visible(ImGuiMCP::Begin(a_title, nullptr,
			ImGuiMCP::ImGuiWindowFlags_NoCollapse)) {}
		~Window() { ImGuiMCP::End(); }
		bool Visible() const { return m_visible; }
		Window(const Window&) = delete;
		Window& operator=(const Window&) = delete;
	private:
		bool m_visible;
	};

	class Columns
	{
	public:
		explicit Columns(const char* a_id) : m_open(ImGuiMCP::BeginTable(a_id,
			Engine::WorkshopUsesColumns(ImGuiMCP::GetContentRegionAvail().x, Em()) ? 2 : 1,
			ImGuiMCP::ImGuiTableFlags_SizingStretchSame | ImGuiMCP::ImGuiTableFlags_NoSavedSettings)) {}
		~Columns() { if (m_open) ImGuiMCP::EndTable(); }
		void Next() { if (m_open) ImGuiMCP::TableNextColumn(); }
		Columns(const Columns&) = delete;
		Columns& operator=(const Columns&) = delete;
	private:
		bool m_open;
	};

	// Fixed rows do not collapse when positioned near the end of an outer scroll.
	inline float RowsHeight(float a_rows)
	{
		return a_rows * (ImGuiMCP::GetFrameHeightWithSpacing() + 0.8f * Em()) + 2.0f * Em();
	}

	inline void ContinueLine(float a_width)
	{
		ImGuiMCP::SameLine();
		if (ImGuiMCP::GetContentRegionAvail().x < a_width) ImGuiMCP::NewLine();
	}

	inline float ListHeight(float a_rows)
	{
		// Fit one complete button row plus the theme's top/bottom padding and border.
		const float minimum = ImGuiMCP::GetFrameHeightWithSpacing() + 2.0f * Em();
		return (std::max)(minimum, (std::min)(a_rows * Em() * 1.8f,
			ImGuiMCP::GetContentRegionAvail().y * 0.7f));
	}

	inline void Section(const char* a_title, const char* a_help = nullptr)
	{
		ImGuiMCP::Spacing();
		ImGuiMCP::TextColored(kBrass, "%s", a_title);
		if (a_help) ImGuiMCP::TextWrapped("%s", a_help);
		ImGuiMCP::Separator();
	}

	inline bool PrimaryButton(const char* a_label)
	{
		ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, kBrass);
		ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, ImGuiMCP::ImVec4(0.91f, 0.82f, 0.58f, 1.0f));
		ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonActive, ImGuiMCP::ImVec4(0.69f, 0.60f, 0.37f, 1.0f));
		ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text, kCoal);
		const bool pressed = ImGuiMCP::Button(a_label);
		ImGuiMCP::PopStyleColor(4);
		return pressed;
	}

	inline bool HeaderButton(const char* a_label, bool a_primary = false)
	{
		ImGuiMCP::SameLine();
		// Match the local theme's horizontal FramePadding; wrap before drawing.
		const float width = ImGuiMCP::CalcTextSize(a_label, nullptr, true).x + 1.3f * Em();
		if (ImGuiMCP::GetContentRegionAvail().x < width) ImGuiMCP::NewLine();
		return a_primary ? PrimaryButton(a_label) : ImGuiMCP::Button(a_label);
	}

	template <class... Args>
	inline void Warning(const ImGuiMCP::ImVec4& a_color, const char* a_format, Args... a_args)
	{
		ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text, a_color);
		ImGuiMCP::TextWrapped(a_format, a_args...);
		ImGuiMCP::PopStyleColor();
	}

	inline bool Checkbox(const char* a_id, const char* a_caption, bool* a_value)
	{
		bool changed = ImGuiMCP::Checkbox(a_id, a_value);
		ImGuiMCP::SameLine();
		ImGuiMCP::TextWrapped("%s", a_caption);
		// Keep the wrapped caption clickable, like the native checkbox label.
		if (ImGuiMCP::IsItemClicked()) { *a_value = !*a_value; changed = true; }
		return changed;
	}

	inline bool SelectRow(const char* a_id, const char* a_caption, bool a_selected)
	{
		const float width = (std::max)(1.0f, ImGuiMCP::GetContentRegionAvail().x);
		const auto textSize = ImGuiMCP::CalcTextSize(a_caption, nullptr, false, width);
		const auto start = ImGuiMCP::GetCursorPos();
		const bool pressed = ImGuiMCP::Selectable(a_id, a_selected, 0,
			ImGuiMCP::ImVec2(0.0f, textSize.y + Em() * 0.5f));
		const auto next = ImGuiMCP::GetCursorPos();
		ImGuiMCP::SetCursorPos(start);
		ImGuiMCP::TextWrapped("%s", a_caption);
		ImGuiMCP::SetCursorPos(next);
		return pressed;
	}
}
