#pragma once

// Draws with Dear ImGui where nobody sees it, only to know how big it is.

#include <imgui.h>
#include <imgui_internal.h>

namespace gv::app {

/// How much room what `draw` draws takes. Nothing in it can be used, and what's drawn next goes
/// where it would have gone. Only inside a window.
template<typename Draw>
auto MeasureOffScreen(const Draw& draw) -> ImVec2
{
    // Far right, not left: words with an end to wrap at left of the window wouldn't wrap.
    constexpr ImVec2 kNowhere{100000.f, 100000.f};
    ImGuiWindowTempData& layout = ImGui::GetCurrentWindow()->DC;
    const ImVec2 cursor = layout.CursorPos;
    const ImVec2 farthest = layout.CursorMaxPos;
    const bool isSetPos = layout.IsSetPos;

    ImGui::PushClipRect(kNowhere, kNowhere, false);
    ImGui::PushItemFlag(ImGuiItemFlags_Disabled | ImGuiItemFlags_NoNav, true);
    ImGui::PushID("measured");
    ImGui::SetCursorScreenPos(kNowhere);
    ImGui::BeginGroup();
    draw();
    ImGui::EndGroup();
    const ImVec2 size = ImGui::GetItemRectSize();
    ImGui::PopID();
    ImGui::PopItemFlag();
    ImGui::PopClipRect();

    layout.CursorPos = cursor;
    layout.CursorMaxPos = farthest; // else the window would scroll to there
    layout.IsSetPos = isSetPos;     // else Dear ImGui waits for something to be put there
    return size;
}

} // namespace gv::app
