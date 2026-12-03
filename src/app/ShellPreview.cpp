// The Preview pane: the live output letterboxed like fullscreen, a drop target that puts a preset in the live
// scene, and the Fullscreen button.

#include "app/Shell.hpp"

#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"
#include "common/FitRect.hpp"

#include <imgui.h>
#include <imgui_internal.h>

namespace gv::app {

namespace {

/// The presented texture, letterboxed like the fullscreen output; the panel's black background is the bars.
void DrawPreviewImage(const ShellState& state)
{
    const auto* engine = state.engine;
    if (state.preview == 0 || engine == nullptr)
        return;
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const Rect fit = FitRect(engine->RenderWidth(), engine->RenderHeight(), static_cast<int>(available.x), static_cast<int>(available.y));
    if (fit.width <= 0 || fit.height <= 0)
        return;
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + static_cast<float>(fit.x), ImGui::GetCursorPosY() + static_cast<float>(fit.y)));
    // GL textures are bottom-up; flip V.
    ImGui::Image(static_cast<ImTextureID>(state.preview), ImVec2(static_cast<float>(fit.width), static_cast<float>(fit.height)), ImVec2(0, 1),
                 ImVec2(1, 0));
}

/// Fullscreen button, bottom right of the panel.
void DrawFullscreenButton(AppActions& actions)
{
    const char* label = "Fullscreen";
    const ImVec2 padding = ImGui::GetStyle().FramePadding;
    const ImVec2 buttonSize(ImGui::CalcTextSize(label).x + padding.x * 2.f, ImGui::GetFrameHeight());
    const ImVec2 regionMax = ImGui::GetWindowContentRegionMax();
    ImGui::SetCursorPos(ImVec2(regionMax.x - buttonSize.x - 10.f, regionMax.y - buttonSize.y - 10.f));
    if (ImGui::Button(label, buttonSize))
    {
        actions.ToggleFullscreen();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Show only the visuals on this screen. Cmd+F or Esc to come back.");
}

} // namespace

void Shell::DrawPreview(const ShellState& state, AppActions& actions)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 1));
    ImGui::Begin(kPreview);
    DrawPreviewImage(state);
    AcceptPresetDropOnPreview(state, actions);
    DrawFullscreenButton(actions);
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void Shell::AcceptPresetDropOnPreview(const ShellState& state, AppActions& actions)
{
    const auto* engine = state.engine;
    if (engine == nullptr || engine->LiveScene() < 0 || ImGui::GetDragDropPayload() == nullptr ||
        !ImGui::GetDragDropPayload()->IsDataType(kPresetDragPayload))
        return;
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (ImGui::BeginDragDropTargetCustom(window->InnerRect, window->ID))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPresetDragPayload))
            ReplaceLivePreset(state, actions, static_cast<const char*>(payload->Data));
        ImGui::EndDragDropTarget();
    }
}

} // namespace gv::app
