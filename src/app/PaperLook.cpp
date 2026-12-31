// Swaps the editor's look for the 3D graph's, and back. See PaperLook.hpp.

#include "app/PaperLook.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>

namespace gv::app {

namespace {

constexpr const char* kFontName = "3D graph";

/// `share` of the way from `from` to `to`.
auto Mixed(ImVec4 from, ImVec4 to, float share) -> ImVec4
{
    return {from.x + (to.x - from.x) * share, from.y + (to.y - from.y) * share,
            from.z + (to.z - from.z) * share, 1.f};
}

auto Faint(ImVec4 colour, float opacity) -> ImVec4
{
    return {colour.x, colour.y, colour.z, opacity};
}

auto PaperTheme(Theme theme, ImVec4 ink, ImVec4 paper) -> Theme
{
    theme.text = theme.accent = theme.accentActive = theme.ok = ink;
    theme.warning = kGraphAmber;
    theme.dimText = Mixed(paper, ink, 0.6f);
    theme.starOff = theme.starHover = Mixed(paper, ink, 0.5f);
    theme.thumbnailHover = Faint(ink, 0.5f);
    theme.listScrollTrack = Faint(ink, 0.12f);
    theme.listScrollThumb = Faint(ink, 0.6f);
    theme.pinRounding = theme.pictureRounding = 0.f;
    return theme;
}

void DrawInInk(ImGuiStyle& style, ImVec4 ink, ImVec4 paper)
{
    ImVec4* colours = style.Colors;
    const ImVec4 pointedAt = Mixed(paper, ink, 0.12f);
    const ImVec4 pressed = Mixed(paper, ink, 0.28f);

    for (const ImGuiCol each : {ImGuiCol_Text, ImGuiCol_Border, ImGuiCol_CheckMark,
                                ImGuiCol_Separator, ImGuiCol_NavCursor, ImGuiCol_InputTextCursor})
        colours[each] = ink;
    for (const ImGuiCol each : {ImGuiCol_FrameBg, ImGuiCol_Button, ImGuiCol_PopupBg,
                                ImGuiCol_ChildBg, ImGuiCol_ScrollbarBg})
        colours[each] = paper;
    for (const ImGuiCol each :
         {ImGuiCol_FrameBgHovered, ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered})
        colours[each] = pointedAt;
    for (const ImGuiCol each : {ImGuiCol_FrameBgActive, ImGuiCol_ButtonActive, ImGuiCol_Header,
                                ImGuiCol_HeaderActive, ImGuiCol_TextSelectedBg})
        colours[each] = pressed;
    colours[ImGuiCol_TextDisabled] = Mixed(paper, ink, 0.6f);
}

void DrawSquare(ImGuiStyle& style)
{
    style.FrameRounding = style.PopupRounding = style.ChildRounding = 0.f;
    style.GrabRounding = style.ScrollbarRounding = 0.f;
    style.FrameBorderSize = style.PopupBorderSize = style.ChildBorderSize = 1.f;
    style.FramePadding = {6.f, 3.f};
    style.ItemSpacing = {6.f, 6.f};
    style.ItemInnerSpacing = {6.f, 4.f};
}

} // namespace

void AddPixelFont()
{
    ImFontConfig config;
    config.SizePixels = kPixelLetters;
    std::snprintf(config.Name, sizeof config.Name, "%s", kFontName);
    ImGui::GetIO().Fonts->AddFontDefaultBitmap(&config);
}

auto FindPixelFont() -> ImFont*
{
    const auto& fonts = ImGui::GetIO().Fonts->Fonts;
    const auto found = std::ranges::find_if(fonts, [](const ImFont* font) {
        return std::string_view(font->GetDebugName()) == kFontName;
    });
    return found != fonts.end() ? *found : nullptr;
}

PaperLook::PaperLook(bool isInverted)
    : m_style(ImGui::GetStyle())
    , m_theme(CurrentTheme())
{
    const ImVec4 ink = isInverted ? kGraphPaper : kGraphInk;
    const ImVec4 paper = isInverted ? kGraphInk : kGraphPaper;

    ImGui::PushFont(FindPixelFont(), kBlockLetters); // null keeps the one in use
    DrawInInk(ImGui::GetStyle(), ink, paper);
    DrawSquare(ImGui::GetStyle());
    UseTheme(PaperTheme(m_theme, ink, paper));
}

PaperLook::~PaperLook()
{
    ImGui::PopFont();
    ImGui::GetStyle() = m_style;
    UseTheme(m_theme);
}

} // namespace gv::app
