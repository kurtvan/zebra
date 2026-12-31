// The editor's look in ImGui's terms: the current theme's font, spacing, rounding and colours
// (Theme.hpp) put into ImGui's style. Shell::ApplyTheme runs at startup and whenever theme.json
// changes, between frames (see AppTheme.cpp).

#include "app/Shell.hpp"

#include "app/FontFiles.hpp"
#include "app/PaperLook.hpp"
#include "app/Theme.hpp"
#include "app/ThemeJson.hpp"
#include "common/paths.hpp"

#include <imgui.h>

#include <filesystem>
#include <optional>

namespace gv::app {

namespace {

const ImVec4 kTransparent{};

/// Fills the glyphs the last added font hasn't got from the font in `file`.
void AddFallback(const std::filesystem::path& file, float size)
{
    if (!std::filesystem::exists(file))
        return;

    ImFontConfig config;
    config.MergeMode = true;
    ImGui::GetIO().Fonts->AddFontFromFileTTF(file.c_str(), size, &config);
}

/// The 3D graph's font, for the controls on its blocks. It only has plain letters, so a preset's
/// accents and the arrows come from the editor's.
void LoadPixelFont()
{
    if (FindPixelFont() != nullptr)
        return;

    AddPixelFont();
    AddFallback(paths::ResourcesDir() / kBundledFont, kPixelLetters);
    AddFallback(kSymbolFont, kPixelLetters);
}

/// Makes the first of the font files that loads ImGui's default (else ImGui's own stays). Loads
/// only when the theme's path changes; the size is the style's.
void LoadFont(const Theme& theme)
{
    static std::optional<std::string> loadedPath;
    if (theme.fontPath == loadedPath)
        return;

    loadedPath = theme.fontPath;
    ImGuiIO& io = ImGui::GetIO();
    for (const auto& file : ListFontCandidates(theme.fontPath, paths::ResourcesDir()))
    {
        if (!std::filesystem::exists(file))
            continue;

        ImFont* font = io.Fonts->AddFontFromFileTTF(file.c_str(), theme.fontSize);
        if (font == nullptr)
            continue;

        AddFallback(kSymbolFont, theme.fontSize);
        io.FontDefault = font;
        return;
    }
}

void ApplySpacingAndRounding(const Theme& theme, ImGuiStyle& style)
{
    style.FontSizeBase = theme.fontSize;
    style.WindowPadding = theme.windowPadding;
    style.FramePadding = theme.framePadding;
    style.ItemSpacing = theme.itemSpacing;
    style.ItemInnerSpacing = theme.itemInnerSpacing;
    style.CellPadding = theme.cellPadding;
    style.ScrollbarSize = theme.scrollbarSize;
    style.GrabMinSize = theme.grabMinSize;
    style.WindowRounding = theme.windowRounding;
    style.ChildRounding = theme.childRounding;
    style.FrameRounding = theme.frameRounding;
    style.PopupRounding = theme.popupRounding;
    style.ScrollbarRounding = theme.scrollbarRounding;
    style.GrabRounding = theme.grabRounding;
    style.TabRounding = theme.tabRounding;
    style.WindowBorderSize = theme.windowBorderSize;
    style.FrameBorderSize = theme.frameBorderSize;
    style.TabBarBorderSize = theme.tabBarBorderSize;
    style.DockingSeparatorSize = theme.dockingSeparatorSize;
}

/// Text, windows, title bars and tabs.
void ApplySurfaceColours(const Theme& theme, ImVec4* c)
{
    c[ImGuiCol_Text] = theme.text;
    c[ImGuiCol_TextDisabled] = theme.dimText;
    c[ImGuiCol_WindowBg] = theme.panel;
    c[ImGuiCol_ChildBg] = theme.panel;
    c[ImGuiCol_PopupBg] = theme.popup;
    c[ImGuiCol_MenuBarBg] = theme.background;
    c[ImGuiCol_DockingEmptyBg] = theme.background;
    c[ImGuiCol_Border] = theme.border;
    c[ImGuiCol_TitleBg] = theme.background;
    c[ImGuiCol_TitleBgActive] = theme.background;
    c[ImGuiCol_TitleBgCollapsed] = theme.background;
    c[ImGuiCol_Tab] = theme.background;
    c[ImGuiCol_TabHovered] = theme.hover;
    c[ImGuiCol_TabSelected] = theme.panel;
    c[ImGuiCol_TabDimmed] = theme.background;
    c[ImGuiCol_TabDimmedSelected] = theme.panel;
    c[ImGuiCol_TabSelectedOverline] = theme.accent;
    c[ImGuiCol_TableHeaderBg] = theme.background;
    c[ImGuiCol_TableRowBg] = kTransparent;
    c[ImGuiCol_TableRowBgAlt] = theme.tableRowAlt;
}

/// Fields, buttons, headers, sliders, separators and the accent-coloured bits.
void ApplyControlColours(const Theme& theme, ImVec4* c)
{
    const ImVec4 accent = theme.accent;

    c[ImGuiCol_FrameBg] = theme.raised;
    c[ImGuiCol_FrameBgHovered] = theme.hover;
    c[ImGuiCol_FrameBgActive] = theme.hover;
    c[ImGuiCol_Button] = theme.raised;
    c[ImGuiCol_ButtonHovered] = theme.hover;
    c[ImGuiCol_ButtonActive] = theme.pressed;
    c[ImGuiCol_Header] = theme.selection;
    c[ImGuiCol_HeaderHovered] = theme.selectionHover;
    c[ImGuiCol_HeaderActive] = theme.selectionActive;
    c[ImGuiCol_CheckMark] = accent;
    // See-through, so a slider's number reads with the handle over it.
    const ImVec4 active = theme.accentActive;
    c[ImGuiCol_SliderGrab] = ImVec4(accent.x, accent.y, accent.z, 0.45f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(active.x, active.y, active.z, 0.6f);
    c[ImGuiCol_Separator] = theme.separator;
    c[ImGuiCol_SeparatorHovered] = accent;
    c[ImGuiCol_SeparatorActive] = accent;
    c[ImGuiCol_ResizeGrip] = kTransparent;
    c[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.5f);
    c[ImGuiCol_PlotLines] = accent;
    c[ImGuiCol_PlotHistogram] = accent;
    c[ImGuiCol_DragDropTarget] = accent;
    c[ImGuiCol_NavCursor] = accent;
}

/// The theme's "imguiColours": any of ImGui's own colours, by name, over the roles.
void ApplyImGuiColours(const Theme& theme, ImVec4* c)
{
    for (const auto& [name, colour] : theme.imguiColours)
    {
        const int index = ImGuiColourIndex(name);
        if (index >= 0)
            c[index] = colour;
    }
}

} // namespace

void Shell::ApplyTheme()
{
    const Theme& theme = CurrentTheme();
    LoadFont(theme);
    LoadPixelFont();

    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark(&style);
    ApplySpacingAndRounding(theme, style);
    ApplySurfaceColours(theme, style.Colors);
    ApplyControlColours(theme, style.Colors);
    ApplyImGuiColours(theme, style.Colors);
}

} // namespace gv::app
