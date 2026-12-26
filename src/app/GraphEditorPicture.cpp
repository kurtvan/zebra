// The picture behind the node graph: where it comes from (PictureBehindGraph), drawing it
// letterboxed and dimmed, the clean view that hides the graph (Tab, CleanViewKey.hpp), and the
// toolbar's Dim, Clean view and Fullscreen controls. GraphEditor::Draw (GraphEditor.cpp) calls
// these around the canvas.

#include "app/GraphEditor.hpp"

#include "app/Help.hpp"
#include "app/Settings.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "app/nodes/ValueSlider.hpp"
#include "common/FitRect.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <string>

namespace gv::app {

namespace {

/// `colour` with its alpha replaced by `alpha` (0 to 1).
auto WithAlpha(ImU32 colour, float alpha) -> ImU32
{
    const auto alphaByte = static_cast<ImU32>(alpha * 255.f);
    return (colour & ~IM_COL32_A_MASK) | (alphaByte << IM_COL32_A_SHIFT);
}

/// Where `picture` goes in the canvas at `origin`: as big as fits in `size`, centred, like the
/// fullscreen output.
auto PlacePicture(const GraphEditor::CanvasPicture& picture, ImVec2 origin, ImVec2 size) -> ImRect
{
    const Rect fit =
        FitRect(picture.width, picture.height, static_cast<int>(size.x), static_cast<int>(size.y));

    const ImVec2 min(origin.x + static_cast<float>(fit.x), origin.y + static_cast<float>(fit.y));
    const ImVec2 max(min.x + static_cast<float>(fit.width), min.y + static_cast<float>(fit.height));
    return {min, max};
}

} // namespace

auto GraphEditor::PictureBehindGraph(const ShellState& state) -> CanvasPicture
{
    // The live output, as the Preview pane used to show it. Showing another scene's picture (the
    // one being edited) only needs a different texture, size and scene here.
    const engine::Engine* engine = state.engine;

    if (engine == nullptr || state.preview == 0)
        return {};

    return {state.preview, engine->RenderWidth(), engine->RenderHeight(), engine->LiveScene()};
}

void GraphEditor::DrawPicture(const CanvasPicture& picture, const CanvasArea& area, float dim)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Theme& theme = CurrentTheme();
    const bool hasPicture = picture.texture != 0 && picture.width > 0 && picture.height > 0;

    if (!hasPicture)
    {
        draw->AddRectFilled(area.origin, area.corner, ImGui::GetColorU32(theme.canvasBackground));
        return;
    }

    const ImRect placed = PlacePicture(picture, area.origin, area.size);
    const auto texture = static_cast<ImTextureID>(picture.texture);
    const ImU32 shade = WithAlpha(ImGui::GetColorU32(theme.pictureDim), dim);

    draw->AddRectFilled(area.origin, area.corner, ImGui::GetColorU32(theme.letterbox));
    draw->AddImage(texture, placed.Min, placed.Max, ImVec2(0, 1), ImVec2(1, 0)); // GL is bottom-up
    draw->AddRectFilled(area.origin, area.corner, shade);
}

void GraphEditor::LabelPictureBehind(const ShellState& state,
                                     const CanvasPicture& picture,
                                     int scene,
                                     ImVec2 origin)
{
    const auto& scenes = state.document->Get().scenes;
    const bool showsThisScene = picture.scene == scene;
    const bool showsAScene = picture.scene >= 0 && picture.scene < static_cast<int>(scenes.size());

    if (picture.texture == 0 || showsThisScene)
        return;

    std::string label = "Behind: nothing is live";

    if (showsAScene)
        label = "Behind: live scene \"" + scenes[static_cast<size_t>(picture.scene)].DisplayName() +
                "\"";

    const ImVec2 at(origin.x + 10.f, origin.y + 8.f);
    ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(kDim), label.c_str());
}

void GraphEditor::DrawCleanView(const CanvasPicture& picture, const CanvasArea& area)
{
    DrawPicture(picture, area, 0.f);

    // Takes the clicks and drags, so nothing reaches the hidden graph.
    ImGui::SetCursorScreenPos(area.origin);
    ImGui::InvisibleButton("##clean-view", area.size);
}

// --- The clean-view key
// -------------------------------------------------------------------------------

void GraphEditor::ReadCleanViewKey()
{
    const double now = ImGui::GetTime();
    const bool keyDown = ImGui::IsKeyDown(ImGuiKey_Tab);

    if (m_cleanView.IsHeld() && !keyDown)
        m_cleanView.Release(now); // let go anywhere: the peek ends

    if (!CanvasTakesTab())
        return;

    // Owned, so ImGui's keyboard navigation doesn't also move the focus to a node's control.
    ImGui::SetKeyOwner(ImGuiKey_Tab, ImGui::GetID("clean-view-key"));
    const bool pressed = ImGui::IsKeyPressed(ImGuiKey_Tab, false);

    if (pressed)
        m_cleanView.Press(now);
}

auto GraphEditor::CanvasTakesTab() -> bool
{
    const ImGuiIO& io = ImGui::GetIO();
    const bool typing = io.WantTextInput;
    const bool popupOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    const bool modified = io.KeyCtrl || io.KeySuper || io.KeyAlt || io.KeyShift;
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);

    return (focused || hovered) && !typing && !popupOpen && !modified;
}

// --- Toolbar
// ------------------------------------------------------------------------------------------

void GraphEditor::DrawDimSlider(Settings* settings, AppActions& actions)
{
    if (settings == nullptr)
        return;

    ImGui::SameLine(0.f, 16.f);
    ImGui::SetNextItemWidth(110.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));
    float percent = settings->pictureDim * 100.f;

    if (DrawValueSlider("##dim", percent, 0.f, kMaxPictureDim * 100.f, "Dim %.0f%%"))
        settings->pictureDim = percent / 100.f;

    if (ImGui::IsItemDeactivatedAfterEdit())
        actions.SettingsChanged();

    ImGui::PopStyleVar();

    if (ImGui::IsItemHovered())
        ShowTip("How dark the picture behind the nodes is, so they stay readable.");
}

void GraphEditor::DrawCleanViewToggle()
{
    ImGui::SameLine(0.f, 16.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));
    bool clean = m_cleanView.IsClean();

    if (ImGui::Checkbox("Clean view", &clean))
        m_cleanView.Toggle();

    ImGui::PopStyleVar();

    if (ImGui::IsItemHovered())
        ShowTip("Hides the graph to show the picture at full brightness.\n"
                "Hold Tab to peek; tap Tab to keep it, and again to bring the graph back.");
}

void GraphEditor::DrawFullscreenButton(AppActions& actions)
{
    ImGui::SameLine(0.f, 16.f);

    if (ImGui::SmallButton("Fullscreen"))
        actions.ToggleFullscreen();

    if (ImGui::IsItemHovered())
        ShowTip("Show only the visuals on this screen. Cmd+F or Esc to come back.");
}

} // namespace gv::app
