// The editor's look: the system UI font, spacing and rounding, and the dark colour scheme with its teal accent.
// Shell::ApplyTheme runs once before the first frame (see Shell.hpp).

#include "app/Shell.hpp"

#include "app/Widgets.hpp"

#include <imgui.h>

#include <filesystem>

namespace gv::app {

namespace {

const ImVec4 kBackground{0.105f, 0.11f, 0.12f, 1.f};
const ImVec4 kPanel{0.14f, 0.145f, 0.16f, 1.f};
const ImVec4 kRaised{0.19f, 0.20f, 0.22f, 1.f};
const ImVec4 kHover{0.24f, 0.25f, 0.28f, 1.f};

/// The system UI font where available (it's on every Mac; not redistributed), else ImGui's default.
void LoadSystemFont()
{
    ImGuiIO& io = ImGui::GetIO();
    for (const char* path : {"/System/Library/Fonts/SFNS.ttf", "/System/Library/Fonts/Helvetica.ttc"})
    {
        if (std::filesystem::exists(path) && io.Fonts->AddFontFromFileTTF(path, 15.0f) != nullptr)
            break;
    }
}

void ApplySpacingAndRounding(ImGuiStyle& style)
{
    style.WindowPadding = ImVec2(12, 10);
    style.FramePadding = ImVec2(9, 6);
    style.ItemSpacing = ImVec2(9, 7);
    style.ItemInnerSpacing = ImVec2(7, 5);
    style.CellPadding = ImVec2(7, 6);
    style.ScrollbarSize = 13;
    style.GrabMinSize = 12;
    style.WindowRounding = 6;
    style.ChildRounding = 6;
    style.FrameRounding = 5;
    style.PopupRounding = 6;
    style.ScrollbarRounding = 6;
    style.GrabRounding = 5;
    style.TabRounding = 5;
    style.WindowBorderSize = 0;
    style.FrameBorderSize = 0;
    style.TabBarBorderSize = 0;
    style.DockingSeparatorSize = 3;
}

/// Text, windows, title bars and tabs.
void ApplySurfaceColours(ImVec4* c)
{
    c[ImGuiCol_Text] = ImVec4(0.92f, 0.93f, 0.95f, 1.f);
    c[ImGuiCol_TextDisabled] = kDim;
    c[ImGuiCol_WindowBg] = kPanel;
    c[ImGuiCol_ChildBg] = kPanel;
    c[ImGuiCol_PopupBg] = ImVec4(0.16f, 0.17f, 0.19f, 0.98f);
    c[ImGuiCol_MenuBarBg] = kBackground;
    c[ImGuiCol_DockingEmptyBg] = kBackground;
    c[ImGuiCol_Border] = ImVec4(0.22f, 0.23f, 0.25f, 1.f);
    c[ImGuiCol_TitleBg] = kBackground;
    c[ImGuiCol_TitleBgActive] = kBackground;
    c[ImGuiCol_TitleBgCollapsed] = kBackground;
    c[ImGuiCol_Tab] = kBackground;
    c[ImGuiCol_TabHovered] = kHover;
    c[ImGuiCol_TabSelected] = kPanel;
    c[ImGuiCol_TabDimmed] = kBackground;
    c[ImGuiCol_TabDimmedSelected] = kPanel;
    c[ImGuiCol_TabSelectedOverline] = kAccent;
    c[ImGuiCol_TableHeaderBg] = kBackground;
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.025f);
}

/// Fields, buttons, headers, sliders, separators and the accent-coloured bits.
void ApplyControlColours(ImVec4* c)
{
    c[ImGuiCol_FrameBg] = kRaised;
    c[ImGuiCol_FrameBgHovered] = kHover;
    c[ImGuiCol_FrameBgActive] = kHover;
    c[ImGuiCol_Button] = kRaised;
    c[ImGuiCol_ButtonHovered] = kHover;
    c[ImGuiCol_ButtonActive] = ImVec4(0.29f, 0.31f, 0.34f, 1.f);
    c[ImGuiCol_Header] = ImVec4(0.20f, 0.36f, 0.36f, 0.85f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.30f, 0.31f, 1.f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.24f, 0.42f, 0.42f, 1.f);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.39f, 0.84f, 0.82f, 1.f);
    c[ImGuiCol_Separator] = ImVec4(0.22f, 0.23f, 0.25f, 1.f);
    c[ImGuiCol_SeparatorHovered] = kAccent;
    c[ImGuiCol_SeparatorActive] = kAccent;
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_DockingPreview] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.5f);
    c[ImGuiCol_PlotLines] = kAccent;
    c[ImGuiCol_PlotHistogram] = kAccent;
    c[ImGuiCol_DragDropTarget] = kAccent;
    c[ImGuiCol_NavCursor] = kAccent;
}

} // namespace

void Shell::ApplyTheme()
{
    LoadSystemFont();
    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark(&style);
    ApplySpacingAndRounding(style);
    ApplySurfaceColours(style.Colors);
    ApplyControlColours(style.Colors);
}

} // namespace gv::app
